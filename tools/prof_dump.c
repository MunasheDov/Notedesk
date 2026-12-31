/*
 * Zero-Dependency Spall v3 Trace Inspector (Pure C11, built on base/nob.h + base/base_prof.h).
 * Ported from FastC tools/prof_dump.c — prints sorted hotspot tables (Calls, Total ms, Avg/P50/P95/Max us).
 *
 * Usage:
 *   bin/prof_dump <trace.spall> [--spikes <ms>] [--zone <substr>]
 */

#include "base/nob.h"
#include "base/base_prof.h"

typedef struct {
    char  name[256];
    u64   calls;
    f64   total_us;
    f64   min_us;
    f64   max_us;
    f64  *samples;
    isize cap;
} ZoneStat;

typedef struct {
    char name[256];
    u64  t0;
} StackFrame;

typedef struct {
    u32         pid;
    u32         tid;
    char        proc_name[256];
    char        name[256];
    StackFrame *stack;
    isize       depth;
    isize       stack_cap;
    ZoneStat   *zones;
    isize       n_zones;
    isize       zone_cap;
    u64         events;
} ThreadState;

static ThreadState *g_threads = 0;
static isize        g_nthreads = 0;
static isize        g_thread_cap = 0;

static void *grow_arr(void *p, isize *cap, usize stride) {
    isize ncap = (*cap > 0) ? (*cap * 2) : 8;
    void *np = nob_xrealloc(p, (usize)ncap * stride);
    *cap = ncap;
    return np;
}

static ThreadState *get_thread(u32 pid, u32 tid) {
    for (isize i = 0; i < g_nthreads; ++i) {
        if (g_threads[i].pid == pid && g_threads[i].tid == tid) return &g_threads[i];
    }
    if (g_nthreads >= g_thread_cap) {
        g_threads = (ThreadState *)grow_arr(g_threads, &g_thread_cap, sizeof(*g_threads));
    }
    ThreadState *t = &g_threads[g_nthreads++];
    mem_zero(t, sizeof(*t));
    t->pid = pid;
    t->tid = tid;
    cstr_fmt(t->name, (isize)sizeof(t->name), "tid-%u", tid);
    return t;
}

static ZoneStat *get_zone(ThreadState *t, const char *name) {
    for (isize i = 0; i < t->n_zones; ++i) {
        if (cstr_eq(t->zones[i].name, name)) return &t->zones[i];
    }
    if (t->n_zones >= t->zone_cap) {
        t->zones = (ZoneStat *)grow_arr(t->zones, &t->zone_cap, sizeof(*t->zones));
    }
    ZoneStat *z = &t->zones[t->n_zones++];
    mem_zero(z, sizeof(*z));
    cstr_copy_cstr(z->name, (isize)sizeof(z->name), name);
    z->min_us = 1e18;
    return z;
}

static void sort_f64_asc(f64 *arr, isize n) {
    for (isize start = n / 2; start > 0; --start) {
        isize root = start - 1;
        for (;;) {
            isize child = root * 2 + 1;
            if (child >= n) break;
            if (child + 1 < n && arr[child] < arr[child + 1]) child++;
            if (arr[root] < arr[child]) {
                f64 tmp = arr[root];
                arr[root] = arr[child];
                arr[child] = tmp;
                root = child;
            } else {
                break;
            }
        }
    }
    for (isize end = n; end > 1; --end) {
        f64 tmp = arr[end - 1];
        arr[end - 1] = arr[0];
        arr[0] = tmp;
        isize root = 0;
        isize lim = end - 1;
        for (;;) {
            isize child = root * 2 + 1;
            if (child >= lim) break;
            if (child + 1 < lim && arr[child] < arr[child + 1]) child++;
            if (arr[root] < arr[child]) {
                f64 t = arr[root];
                arr[root] = arr[child];
                arr[child] = t;
                root = child;
            } else {
                break;
            }
        }
    }
}

static void sort_zones_desc(ZoneStat *arr, isize n) {
    for (isize i = 1; i < n; ++i) {
        ZoneStat key = arr[i];
        isize j = i;
        while (j > 0 && arr[j - 1].total_us < key.total_us) {
            arr[j] = arr[j - 1];
            j--;
        }
        arr[j] = key;
    }
}

int main(int argc, char **argv) {
    if (argc < 2) {
        nob_die("usage: prof_dump <trace.spall> [--spikes <ms>] [--zone <substr>]");
    }
    const char *path = argv[1];
    f64 spike_ms = -1.0;
    const char *zone_filter = 0;
    for (i32 i = 2; i < argc; ++i) {
        if (cstr_eq(argv[i], "--spikes") && i + 1 < argc) {
            str_parse_f64(str_from_cstr(argv[++i]), &spike_ms);
        } else if (cstr_eq(argv[i], "--zone") && i + 1 < argc) {
            zone_filter = argv[++i];
        } else {
            nob_die("unknown option: %s", argv[i]);
        }
    }

    isize fsize = 0;
    u8 *buf = (u8 *)nob_read_file(path, &fsize);
    if (!buf || fsize < (isize)sizeof(SpallHeader)) {
        nob_die("failed to read valid .spall trace: %s", path);
    }

    SpallHeader hdr = {0};
    mem_copy(&hdr, buf, sizeof(hdr));
    if (hdr.magic_header != (u64)SPALL_MAGIC_V3 || hdr.version != (u64)SPALL_VER_V3) {
        nob_die("unsupported .spall header: magic=0x%llx ver=%llu", hdr.magic_header, hdr.version);
    }
    f64 ts_to_us = hdr.timestamp_unit * 1e-3;

    u64 t_min = ~0ULL;
    u64 t_max = 0;
    isize pos = (isize)sizeof(SpallHeader);
    i32 chunks = 0;

    while (pos + (isize)sizeof(SpallBufferHeader) <= fsize) {
        SpallBufferHeader bh = {0};
        mem_copy(&bh, buf + pos, sizeof(bh));
        pos += (isize)sizeof(bh);
        if (pos + (isize)bh.size > fsize) nob_die("truncated chunk in %s", path);
        isize chunk_end = pos + (isize)bh.size;
        chunks++;

        ThreadState *t = get_thread(bh.pid, bh.tid);
        while (pos < chunk_end) {
            u8 type = buf[pos];
            if (type == SPALL_EV_BEGIN) {
                if (pos + (isize)sizeof(SpallBeginEvent) > chunk_end) nob_die("truncated begin");
                SpallBeginEvent ev = {0};
                mem_copy(&ev, buf + pos, sizeof(ev));
                pos += (isize)sizeof(ev);
                if (pos + (isize)ev.name_length + (isize)ev.args_length > chunk_end) nob_die("truncated begin name");
                if (ev.when < t_min) t_min = ev.when;
                if (ev.when > t_max) t_max = ev.when;
                if (t->depth >= t->stack_cap) {
                    t->stack = (StackFrame *)grow_arr(t->stack, &t->stack_cap, sizeof(*t->stack));
                }
                StackFrame *sf = &t->stack[t->depth++];
                mem_copy(sf->name, buf + pos, ev.name_length);
                sf->name[ev.name_length] = 0;
                sf->t0 = ev.when;
                pos += (isize)ev.name_length + (isize)ev.args_length;
                t->events++;
            } else if (type == SPALL_EV_END) {
                if (pos + (isize)sizeof(SpallEndEvent) > chunk_end) nob_die("truncated end");
                SpallEndEvent ev = {0};
                mem_copy(&ev, buf + pos, sizeof(ev));
                pos += (isize)sizeof(ev);
                if (ev.when > t_max) t_max = ev.when;
                if (t->depth > 0) {
                    StackFrame *sf = &t->stack[--t->depth];
                    f64 dur_us = (ev.when >= sf->t0) ? (f64)(ev.when - sf->t0) * ts_to_us : 0.0;
                    ZoneStat *z = get_zone(t, sf->name);
                    if ((isize)z->calls >= z->cap) {
                        z->samples = (f64 *)grow_arr(z->samples, &z->cap, sizeof(*z->samples));
                    }
                    z->samples[z->calls++] = dur_us;
                    z->total_us += dur_us;
                    if (dur_us < z->min_us) z->min_us = dur_us;
                    if (dur_us > z->max_us) z->max_us = dur_us;
                    if (spike_ms >= 0.0 && dur_us >= spike_ms * 1000.0 &&
                        (!zone_filter || str_contains_nocase(str_from_cstr(sf->name), str_from_cstr(zone_filter)))) {
                        f64 rel_ms = (t_min != ~0ULL && sf->t0 >= t_min) ? (f64)(sf->t0 - t_min) * ts_to_us * 0.001 : 0.0;
                        nob_print("  t=%8.1fms [%-12s] %-26s %8.2f ms\n", rel_ms, t->name, sf->name, dur_us * 0.001);
                    }
                }
                t->events++;
            } else if (type == SPALL_EV_NAME_THREAD || type == SPALL_EV_NAME_PROCESS) {
                if (pos + (isize)sizeof(SpallNameEvent) > chunk_end) nob_die("truncated name");
                SpallNameEvent ev = {0};
                mem_copy(&ev, buf + pos, sizeof(ev));
                pos += (isize)sizeof(ev);
                if (pos + (isize)ev.name_length > chunk_end) nob_die("truncated name bytes");
                char *dst = (type == SPALL_EV_NAME_THREAD) ? t->name : t->proc_name;
                mem_copy(dst, buf + pos, ev.name_length);
                dst[ev.name_length] = 0;
                pos += (isize)ev.name_length;
            } else if (type == SPALL_EV_PAD_SKIP) {
                if (pos + (isize)sizeof(SpallPadSkipEvent) > chunk_end) nob_die("truncated pad");
                SpallPadSkipEvent ev = {0};
                mem_copy(&ev, buf + pos, sizeof(ev));
                pos += (isize)sizeof(ev) + (isize)ev.size;
            } else {
                nob_die("unknown spall event type %u", (u32)type);
            }
        }
    }

    f64 span_ms = (t_min != ~0ULL && t_max >= t_min) ? (f64)(t_max - t_min) * ts_to_us * 0.001 : 0.0;
    nob_print("\n=== Spall Trace: %s (%.1f KB, %d chunks, %.1f ms span, %lld threads) ===\n",
              path, (f64)fsize / 1024.0, chunks, span_ms, (i64)g_nthreads);

    for (isize i = 0; i < g_nthreads; ++i) {
        ThreadState *t = &g_threads[i];
        if (t->n_zones > 1) sort_zones_desc(t->zones, t->n_zones);
        nob_print("\nThread [%s%s%s] (tid=%u, %llu events):\n",
                  t->proc_name[0] ? t->proc_name : "", t->proc_name[0] ? "/" : "",
                  t->name, t->tid, t->events);
        nob_print("  %-28s  %7s  %9s  %9s  %9s  %9s  %9s\n",
                  "Zone", "Calls", "Total ms", "Avg us", "P50 us", "P95 us", "Max us");
        for (isize k = 0; k < t->n_zones; ++k) {
            ZoneStat *z = &t->zones[k];
            if (zone_filter && !str_contains_nocase(str_from_cstr(z->name), str_from_cstr(zone_filter))) continue;
            sort_f64_asc(z->samples, (isize)z->calls);
            f64 avg = z->calls ? (z->total_us / (f64)z->calls) : 0.0;
            f64 p50 = z->calls ? z->samples[z->calls / 2] : 0.0;
            f64 p95 = z->calls ? z->samples[(z->calls * 95) / 100] : 0.0;
            nob_print("  %-28s  %7llu  %9.2f  %9.1f  %9.1f  %9.1f  %9.1f\n",
                      z->name, z->calls, z->total_us * 0.001, avg, p50, p95, z->max_us);
        }
    }

    os_mem_free(buf);
    return 0;
}
