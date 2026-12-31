#pragma once

/*
 * Reusable Spall v3 Binary Profiler (Pure C11, Zero Libc, Zero OS Headers).
 * Ported from FastC (host/prof_wire.h + host/prof.c) onto base/base_os.h.
 *
 * - Compiles to ZERO overhead unless BASE_PROFILE is defined to 1.
 * - Produces standard Spall v3 binary traces (.spall) compatible with Spall Web/Native
 *   and tools/prof_dump.c.
 * - Per-thread 256 KiB ringless flush buffer; mutex taken ONLY on flush or shutdown.
 */

#include "base/base_os.h"

enum {
    SPALL_MAGIC_V3     = 0x0BADF00Du,
    SPALL_VER_V3       = 3u,
    SPALL_BUF_BYTES    = 256 * 1024,
    SPALL_MAX_THREADS  = 16,
    SPALL_PATH_CAP     = 512,
    SPALL_OUT_INIT_MB  = 4,
    SPALL_NAME_MAX     = 255,
};

typedef u8 SpallEventType;
enum {
    SPALL_EV_INVALID      = 0,
    SPALL_EV_CUSTOM_DATA  = 1,
    SPALL_EV_STREAM_OVER  = 2,
    SPALL_EV_BEGIN        = 3,
    SPALL_EV_END          = 4,
    SPALL_EV_INSTANT      = 5,
    SPALL_EV_OVERWRITE_TS = 6,
    SPALL_EV_PAD_SKIP     = 7,
    SPALL_EV_NAME_PROCESS = 8,
    SPALL_EV_NAME_THREAD  = 9,
};

#pragma pack(push, 1)

typedef struct {
    u64 magic_header;
    u64 version;
    f64 timestamp_unit;
    u64 must_be_0;
} SpallHeader;

typedef struct {
    u32 size;
    u32 tid;
    u32 pid;
    u64 first_ts;
} SpallBufferHeader;

typedef struct {
    u8  type;
    u64 when;
    u8  name_length;
    u8  args_length;
} SpallBeginEvent;

typedef struct {
    u8  type;
    u64 when;
} SpallEndEvent;

typedef struct {
    u8  type;
    u32 size;
} SpallPadSkipEvent;

typedef struct {
    u8 type;
    u8 name_length;
} SpallNameEvent;

#pragma pack(pop)

BASE_STATIC_ASSERT(sizeof(SpallHeader) == 32,       "SpallHeader wire size");
BASE_STATIC_ASSERT(sizeof(SpallBufferHeader) == 20, "SpallBufferHeader wire size");
BASE_STATIC_ASSERT(sizeof(SpallBeginEvent) == 11,   "SpallBeginEvent wire size");
BASE_STATIC_ASSERT(sizeof(SpallEndEvent) == 9,      "SpallEndEvent wire size");
BASE_STATIC_ASSERT(sizeof(SpallPadSkipEvent) == 5,  "SpallPadSkipEvent wire size");
BASE_STATIC_ASSERT(sizeof(SpallNameEvent) == 2,     "SpallNameEvent wire size");

#if defined(BASE_PROFILE) && BASE_PROFILE

void prof_init(const char *path, const char *proc_name, const char *main_thread_name);
void prof_shutdown(void);
void prof_name_thread(const char *name);
void prof_begin_len(const char *name, isize name_len);
void prof_end(void);
b32  prof_enabled(void);

#define PROF_BEGIN(lit) prof_begin_len((lit), (isize)(sizeof(lit) - 1))
#define PROF_END()      prof_end()

#else

static inline void prof_init(const char *path, const char *proc_name, const char *main_thread_name) {
    (void)path;
    (void)proc_name;
    (void)main_thread_name;
}
static inline void prof_shutdown(void) {}
static inline void prof_name_thread(const char *name) { (void)name; }
static inline void prof_begin_len(const char *name, isize name_len) {
    (void)name;
    (void)name_len;
}
static inline void prof_end(void) {}
static inline b32  prof_enabled(void) { return 0; }

#define PROF_BEGIN(lit) ((void)0)
#define PROF_END()      ((void)0)

#endif

/*
 * Define BASE_PROF_IMPLEMENTATION in exactly ONE translation unit when BASE_PROFILE=1.
 */
#if defined(BASE_PROF_IMPLEMENTATION) && defined(BASE_PROFILE) && BASE_PROFILE

typedef struct {
    u8   *data;
    usize cap;
    usize head;
    u32   tid;
    u64   first_ts;
} ProfThreadBuf;

static struct {
    b32           active;
    u32           pid;
    OS_Mutex      mu;
    char          path[SPALL_PATH_CAP];
    u8           *out_buf;
    isize         out_len;
    isize         out_cap;
    ProfThreadBuf bufs[SPALL_MAX_THREADS];
    i32           buf_count;
} g_prof;

static __thread ProfThreadBuf *t_prof_buf = 0;

static void prof_append_file_locked(const void *data, isize len) {
    if (len <= 0) return;
    if (g_prof.out_len + len > g_prof.out_cap) {
        isize ncap = g_prof.out_cap > 0 ? g_prof.out_cap * 2 : MB(SPALL_OUT_INIT_MB);
        while (ncap < g_prof.out_len + len) ncap *= 2;
        u8 *nb = (u8 *)os_mem_realloc(g_prof.out_buf, (usize)ncap);
        if (!nb) return;
        g_prof.out_buf = nb;
        g_prof.out_cap = ncap;
    }
    mem_copy(g_prof.out_buf + g_prof.out_len, data, (usize)len);
    g_prof.out_len += len;
}

static void prof_flush_buf(ProfThreadBuf *tb, u64 ts) {
    if (!tb || !tb->data || tb->head <= sizeof(SpallBufferHeader)) return;
    if (ts > tb->first_ts) tb->first_ts = ts;
    SpallBufferHeader bh = {
        .size     = (u32)(tb->head - sizeof(SpallBufferHeader)),
        .tid      = tb->tid,
        .pid      = g_prof.pid,
        .first_ts = tb->first_ts,
    };
    mem_copy(tb->data, &bh, sizeof(bh));
    os_mutex_lock(g_prof.mu);
    prof_append_file_locked(tb->data, (isize)tb->head);
    os_mutex_unlock(g_prof.mu);
    tb->head = sizeof(SpallBufferHeader);
}

static ProfThreadBuf *prof_get_tbuf(void) {
    if (!g_prof.active) return 0;
    if (t_prof_buf) return t_prof_buf;
    os_mutex_lock(g_prof.mu);
    if (g_prof.buf_count >= SPALL_MAX_THREADS) {
        os_mutex_unlock(g_prof.mu);
        return 0;
    }
    ProfThreadBuf *tb = &g_prof.bufs[g_prof.buf_count++];
    tb->data = (u8 *)os_mem_alloc(SPALL_BUF_BYTES);
    tb->cap  = tb->data ? SPALL_BUF_BYTES : 0;
    tb->head = sizeof(SpallBufferHeader);
    tb->tid  = (u32)g_prof.buf_count;
    tb->first_ts = 0;
    os_mutex_unlock(g_prof.mu);
    t_prof_buf = tb;
    return tb;
}

static void prof_emit_name(ProfThreadBuf *tb, SpallEventType type, const char *name) {
    if (!tb || !tb->data || !name) return;
    isize n = cstr_len(name);
    if (n > SPALL_NAME_MAX) n = SPALL_NAME_MAX;
    usize need = sizeof(SpallNameEvent) + (usize)n;
    if (tb->head + need > tb->cap) prof_flush_buf(tb, 0);
    SpallNameEvent ev = { .type = type, .name_length = (u8)n };
    mem_copy(tb->data + tb->head, &ev, sizeof(ev));
    tb->head += sizeof(ev);
    if (n > 0) {
        mem_copy(tb->data + tb->head, name, (usize)n);
        tb->head += (usize)n;
    }
}

void prof_init(const char *path, const char *proc_name, const char *main_thread_name) {
    if (g_prof.active || !path || !path[0]) return;
    mem_zero(&g_prof, sizeof(g_prof));
    cstr_copy_cstr(g_prof.path, (isize)sizeof(g_prof.path), path);
    g_prof.mu = os_mutex_create();
    g_prof.pid = 1;
    SpallHeader hdr = {
        .magic_header   = (u64)SPALL_MAGIC_V3,
        .version        = (u64)SPALL_VER_V3,
        .timestamp_unit = 1.0,
        .must_be_0      = 0,
    };
    prof_append_file_locked(&hdr, (isize)sizeof(hdr));
    g_prof.active = 1;
    t_prof_buf = 0;
    ProfThreadBuf *tb = prof_get_tbuf();
    if (tb) {
        if (proc_name && proc_name[0]) prof_emit_name(tb, SPALL_EV_NAME_PROCESS, proc_name);
        if (main_thread_name && main_thread_name[0]) prof_emit_name(tb, SPALL_EV_NAME_THREAD, main_thread_name);
    }
}

void prof_name_thread(const char *name) {
    ProfThreadBuf *tb = prof_get_tbuf();
    if (tb && name && name[0]) prof_emit_name(tb, SPALL_EV_NAME_THREAD, name);
}

void prof_begin_len(const char *name, isize name_len) {
    if (!g_prof.active || !name) return;
    ProfThreadBuf *tb = prof_get_tbuf();
    if (!tb || !tb->data) return;
    if (name_len > SPALL_NAME_MAX) name_len = SPALL_NAME_MAX;
    if (name_len < 0) name_len = 0;
    u64 now = os_now_ns();
    usize need = sizeof(SpallBeginEvent) + (usize)name_len;
    if (tb->head + need > tb->cap) prof_flush_buf(tb, now);
    SpallBeginEvent ev = {
        .type        = SPALL_EV_BEGIN,
        .when        = now,
        .name_length = (u8)name_len,
        .args_length = 0,
    };
    mem_copy(tb->data + tb->head, &ev, sizeof(ev));
    tb->head += sizeof(ev);
    if (name_len > 0) {
        mem_copy(tb->data + tb->head, name, (usize)name_len);
        tb->head += (usize)name_len;
    }
}

void prof_end(void) {
    if (!g_prof.active) return;
    ProfThreadBuf *tb = t_prof_buf;
    if (!tb || !tb->data) return;
    u64 now = os_now_ns();
    if (tb->head + sizeof(SpallEndEvent) > tb->cap) prof_flush_buf(tb, now);
    SpallEndEvent ev = { .type = SPALL_EV_END, .when = now };
    mem_copy(tb->data + tb->head, &ev, sizeof(ev));
    tb->head += sizeof(ev);
}

void prof_shutdown(void) {
    if (!g_prof.active) return;
    g_prof.active = 0;
    for (i32 i = 0; i < g_prof.buf_count; ++i) {
        prof_flush_buf(&g_prof.bufs[i], 0);
        os_mem_free(g_prof.bufs[i].data);
        g_prof.bufs[i].data = 0;
    }
    if (g_prof.out_buf && g_prof.out_len > 0 && g_prof.path[0]) {
        os_fs_write_file_atomic(g_prof.path, g_prof.out_buf, g_prof.out_len);
    }
    os_mem_free(g_prof.out_buf);
    os_mutex_destroy(g_prof.mu);
    mem_zero(&g_prof, sizeof(g_prof));
    t_prof_buf = 0;
}

b32 prof_enabled(void) {
    return g_prof.active;
}

#endif
