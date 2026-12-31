/*
 * tools/notedesk_guest.c — Isolated Shared Native Plugin Guest Host (Pure C11).
 *
 * Compiled to bin/notedesk-guest (Linux, -ldl) and bin/notedesk-guest.exe (Win64).
 * Speaks framed NdgReqHdr / NdgRespHdr binary RPC over raw stdin/stdout pipes,
 * dynamically loads native C-FFI plugins (.so / .dll), and traps fatal plugin faults
 * (SIGSEGV/SIGABRT/SIGFPE/SIGBUS/SIGILL on Linux; Win32 SEH on Win64) with
 * structured crash diagnostics before exiting cleanly for parent quarantine/respawn.
 */

#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE
#endif

#include "base/base.h"
#include "include/notedesk_plugin.h"

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#endif

enum {
    NDG_MAX_PLUGINS   = 32,
    NDG_NAME_CAP      = 128,
    NDG_OP_CAP        = 128,
    NDG_PATH_CAP      = 1024,
    NDG_ERR_CAP       = 512,
    NDG_INFO_CAP      = 16384,
    NDG_OUT_BUF_CAP   = 4 * 1024 * 1024,
    NDG_CRASH_EXIT_LO = 128,
};

typedef struct {
    b32                  used;
    char                 name[NDG_NAME_CAP];
    char                 path[NDG_PATH_CAP];
    void                *lib;
    NdPluginApiVersionFn fn_version;
    NdPluginInfoFn       fn_info;
    NdPluginCallFn       fn_call;
    NdPluginShutdownFn   fn_shutdown;
} NdgPluginSlot;

static NdgPluginSlot g_plugins[NDG_MAX_PLUGINS];
static u8           *g_out_buf = 0;

/* Active call state read by crash handlers (async-signal-safe flat storage) */
static volatile i32 g_in_call = 0;
static volatile i32 g_in_crash = 0;
static volatile u32 g_active_req_id = 0;
static char         g_active_plugin[NDG_NAME_CAP];
static char         g_active_op[NDG_OP_CAP];

/* ---- Raw Binary Pipe I/O (zero stdio buffering or CRLF mangling) ---- */

static b32 ndg_write_all_raw(const u8 *src, usize len) {
    usize done = 0;
    while (done < len) {
#ifdef _WIN32
        HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
        if (!h || h == INVALID_HANDLE_VALUE) return 0;
        DWORD chunk = (len - done > 65536u) ? 65536u : (DWORD)(len - done);
        DWORD wrote = 0;
        if (!WriteFile(h, src + done, chunk, &wrote, 0) || wrote == 0) return 0;
        done += (usize)wrote;
#else
        isize w = (isize)write(STDOUT_FILENO, src + done, len - done);
        if (w > 0) {
            done += (usize)w;
        } else if (w < 0 && errno == EINTR) {
            continue;
        } else {
            return 0;
        }
#endif
    }
    return 1;
}

static void ndg_write_stderr_raw(const char *msg, usize len) {
    if (!msg || len == 0) return;
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_ERROR_HANDLE);
    if (h && h != INVALID_HANDLE_VALUE) {
        DWORD wrote = 0;
        (void)WriteFile(h, msg, (DWORD)len, &wrote, 0);
    }
#else
    isize r = (isize)write(STDERR_FILENO, msg, len);
    (void)r;
#endif
}

static b32 ndg_read_exact_raw(u8 *dst, usize len) {
    usize done = 0;
    while (done < len) {
#ifdef _WIN32
        HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
        if (!h || h == INVALID_HANDLE_VALUE) return 0;
        DWORD chunk = (len - done > 65536u) ? 65536u : (DWORD)(len - done);
        DWORD got = 0;
        if (!ReadFile(h, dst + done, chunk, &got, 0) || got == 0) return 0;
        done += (usize)got;
#else
        isize r = (isize)read(STDIN_FILENO, dst + done, len - done);
        if (r > 0) {
            done += (usize)r;
        } else if (r == 0) {
            return 0;
        } else if (errno == EINTR) {
            continue;
        } else {
            return 0;
        }
#endif
    }
    return 1;
}

/* ---- Async-Signal-Safe String & Framing Helpers ---- */

static usize ndg_safe_append(char *dst, usize pos, usize cap, const char *s) {
    if (!dst || !s || pos + 1 >= cap) return pos;
    while (*s && pos + 1 < cap) dst[pos++] = *s++;
    dst[pos] = 0;
    return pos;
}

static usize ndg_safe_append_hex(char *dst, usize pos, usize cap, u64 v) {
    static const char kHex[] = "0123456789ABCDEF";
    pos = ndg_safe_append(dst, pos, cap, "0x");
    b32 started = 0;
    for (i32 shift = 60; shift >= 0; shift -= 4) {
        u32 nib = (u32)((v >> (u32)shift) & 0xFu);
        if (nib || started || shift == 0) {
            started = 1;
            if (pos + 1 < cap) dst[pos++] = kHex[nib];
        }
    }
    if (pos < cap) dst[pos] = 0;
    return pos;
}

static void ndg_copy_cstr(char *dst, usize cap, const char *src, usize src_len) {
    if (!dst || cap == 0) return;
    usize n = (src_len < cap - 1) ? src_len : (cap - 1);
    if (src && n > 0) memcpy(dst, src, n);
    dst[n] = 0;
}

static b32 ndg_send_resp(u32 req_id, i32 status, const u8 *body, u32 body_len,
                         const char *err, u32 err_len) {
    NdgRespHdr hdr;
    hdr.magic = (u32)NDG_MAGIC;
    hdr.req_id = req_id;
    hdr.status = status;
    hdr.body_len = body_len;
    hdr.err_len = err_len;
    if (!ndg_write_all_raw((const u8 *)&hdr, sizeof(hdr))) return 0;
    if (body_len > 0 && body && !ndg_write_all_raw(body, body_len)) return 0;
    if (err_len > 0 && err && !ndg_write_all_raw((const u8 *)err, err_len)) return 0;
    return 1;
}

static b32 ndg_send_err(u32 req_id, i32 status, const char *msg) {
    const char *m = msg ? msg : "guest error";
    u32 mlen = (u32)strlen(m);
    return ndg_send_resp(req_id, status, 0, 0, m, mlen);
}

/* ---- Crash Trap Diagnostics (Linux POSIX signals & Win64 SEH) ---- */

static void ndg_emit_crash_diag(const char *kind_name, u64 fault_addr) {
    char msg[NDG_ERR_CAP];
    usize n = 0;
    n = ndg_safe_append(msg, n, sizeof(msg), "plugin crashed: ");
    n = ndg_safe_append(msg, n, sizeof(msg), kind_name);
    if (g_in_call) {
        n = ndg_safe_append(msg, n, sizeof(msg), " in ");
        n = ndg_safe_append(msg, n, sizeof(msg), g_active_plugin[0] ? g_active_plugin : "?");
        n = ndg_safe_append(msg, n, sizeof(msg), ".");
        n = ndg_safe_append(msg, n, sizeof(msg), g_active_op[0] ? g_active_op : "?");
    }
    if (fault_addr != 0u) {
        n = ndg_safe_append(msg, n, sizeof(msg), " addr=");
        n = ndg_safe_append_hex(msg, n, sizeof(msg), fault_addr);
    }

    if (g_in_call) {
        (void)ndg_send_resp(g_active_req_id, ND_ERR_CRASHED, 0, 0, msg, (u32)n);
    }
    if (n + 1 < sizeof(msg)) msg[n++] = '\n';
    ndg_write_stderr_raw(msg, n);
}

#ifdef _WIN32
static const char *ndg_win_exc_name(DWORD code) {
    switch (code) {
        case EXCEPTION_ACCESS_VIOLATION:     return "EXCEPTION_ACCESS_VIOLATION";
        case EXCEPTION_INT_DIVIDE_BY_ZERO:   return "EXCEPTION_INT_DIVIDE_BY_ZERO";
        case EXCEPTION_FLT_DIVIDE_BY_ZERO:   return "EXCEPTION_FLT_DIVIDE_BY_ZERO";
        case EXCEPTION_ILLEGAL_INSTRUCTION:  return "EXCEPTION_ILLEGAL_INSTRUCTION";
        case EXCEPTION_STACK_OVERFLOW:       return "EXCEPTION_STACK_OVERFLOW";
        case EXCEPTION_IN_PAGE_ERROR:        return "EXCEPTION_IN_PAGE_ERROR";
        case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "EXCEPTION_ARRAY_BOUNDS_EXCEEDED";
        default:                             return "WIN32_SEH_EXCEPTION";
    }
}

static LONG WINAPI ndg_win_crash_filter(EXCEPTION_POINTERS *ep) {
    if (InterlockedExchange((volatile LONG *)&g_in_crash, 1) != 0) {
        ExitProcess(NDG_CRASH_EXIT_LO + 11u);
    }
    DWORD code = (ep && ep->ExceptionRecord) ? ep->ExceptionRecord->ExceptionCode : 0u;
    u64 addr = (ep && ep->ExceptionRecord) ? (u64)(uptr)ep->ExceptionRecord->ExceptionAddress : 0u;
    ndg_emit_crash_diag(ndg_win_exc_name(code), addr);
    ExitProcess(NDG_CRASH_EXIT_LO + 11u);
    return EXCEPTION_EXECUTE_HANDLER;
}

static void ndg_install_crash_handlers(void) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    SetUnhandledExceptionFilter(ndg_win_crash_filter);
}
#else
static const char *ndg_sig_name(i32 sig) {
    switch (sig) {
        case SIGSEGV: return "SIGSEGV";
        case SIGABRT: return "SIGABRT";
        case SIGFPE:  return "SIGFPE";
        case SIGBUS:  return "SIGBUS";
        case SIGILL:  return "SIGILL";
        default:      return "SIGNAL";
    }
}

static void ndg_sig_handler(int sig, siginfo_t *si, void *uc) {
    (void)uc;
    if (__atomic_exchange_n(&g_in_crash, 1, __ATOMIC_ACQ_REL) != 0) {
        _exit(NDG_CRASH_EXIT_LO + (sig & 0x7F));
    }
    u64 addr = si ? (u64)(uptr)si->si_addr : 0u;
    ndg_emit_crash_diag(ndg_sig_name((i32)sig), addr);
    _exit(NDG_CRASH_EXIT_LO + (sig & 0x7F));
}

static void ndg_install_crash_handlers(void) {
    struct sigaction ign = {0};
    ign.sa_handler = SIG_IGN;
    (void)sigaction(SIGPIPE, &ign, 0);

    struct sigaction sa = {0};
    sa.sa_sigaction = ndg_sig_handler;
    sa.sa_flags = SA_SIGINFO | SA_RESETHAND;
    sigemptyset(&sa.sa_mask);
    (void)sigaction(SIGSEGV, &sa, 0);
    (void)sigaction(SIGABRT, &sa, 0);
    (void)sigaction(SIGFPE, &sa, 0);
    (void)sigaction(SIGBUS, &sa, 0);
    (void)sigaction(SIGILL, &sa, 0);
}
#endif

/* ---- Dynamic Library Loader ---- */

static void *ndg_dl_open(const char *path, char *err_buf, usize err_cap) {
#ifdef _WIN32
    wchar_t wpath[NDG_PATH_CAP];
    int wn = MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, (int)NDG_PATH_CAP);
    if (wn <= 0) {
        ndg_copy_cstr(err_buf, err_cap, "invalid utf-8 plugin path", 25);
        return 0;
    }
    HMODULE m = LoadLibraryW(wpath);
    if (!m) {
        usize p = 0;
        p = ndg_safe_append(err_buf, p, err_cap, "LoadLibraryW failed err=");
        (void)ndg_safe_append_hex(err_buf, p, err_cap, (u64)GetLastError());
    }
    return (void *)m;
#else
    void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        const char *e = dlerror();
        const char *msg = e ? e : "dlopen failed";
        ndg_copy_cstr(err_buf, err_cap, msg, strlen(msg));
    }
    return h;
#endif
}

static void *ndg_dl_sym(void *lib, const char *sym) {
    if (!lib || !sym) return 0;
#ifdef _WIN32
    return (void *)GetProcAddress((HMODULE)lib, sym);
#else
    return dlsym(lib, sym);
#endif
}

static void ndg_dl_close(void *lib) {
    if (!lib) return;
#ifdef _WIN32
    (void)FreeLibrary((HMODULE)lib);
#else
    (void)dlclose(lib);
#endif
}

/* ---- Plugin Slot Registry ---- */

static NdgPluginSlot *ndg_find_plugin(const char *name) {
    for (i32 i = 0; i < NDG_MAX_PLUGINS; ++i) {
        if (g_plugins[i].used && strcmp(g_plugins[i].name, name) == 0) {
            return &g_plugins[i];
        }
    }
    return 0;
}

static void ndg_unload_slot(NdgPluginSlot *slot) {
    if (!slot || !slot->used) return;
    if (slot->fn_shutdown) slot->fn_shutdown();
    ndg_dl_close(slot->lib);
    memset(slot, 0, sizeof(*slot));
}

static void ndg_unload_all(void) {
    for (i32 i = 0; i < NDG_MAX_PLUGINS; ++i) ndg_unload_slot(&g_plugins[i]);
}

static b32 ndg_handle_load(u32 req_id, const char *name, const char *path) {
    if (!name[0] || !path[0]) {
        return ndg_send_err(req_id, ND_ERR_INVALID_ARG, "LOAD requires plugin name and path");
    }
    NdgPluginSlot *existing = ndg_find_plugin(name);
    if (existing) ndg_unload_slot(existing);

    NdgPluginSlot *slot = 0;
    for (i32 i = 0; i < NDG_MAX_PLUGINS; ++i) {
        if (!g_plugins[i].used) {
            slot = &g_plugins[i];
            break;
        }
    }
    if (!slot) return ndg_send_err(req_id, ND_ERR_OVERFLOW, "plugin slot table full");

    char dl_err[NDG_ERR_CAP] = {0};
    void *lib = ndg_dl_open(path, dl_err, sizeof(dl_err));
    if (!lib) return ndg_send_err(req_id, ND_ERR_LOAD_FAIL, dl_err[0] ? dl_err : "failed to load plugin");

    NdPluginApiVersionFn fn_ver = (NdPluginApiVersionFn)ndg_dl_sym(lib, "nd_plugin_api_version");
    NdPluginCallFn fn_call = (NdPluginCallFn)ndg_dl_sym(lib, "nd_plugin_call");
    NdPluginInfoFn fn_info = (NdPluginInfoFn)ndg_dl_sym(lib, "nd_plugin_info");
    NdPluginShutdownFn fn_shut = (NdPluginShutdownFn)ndg_dl_sym(lib, "nd_plugin_shutdown");

    if (!fn_ver || !fn_call) {
        ndg_dl_close(lib);
        return ndg_send_err(req_id, ND_ERR_LOAD_FAIL, "missing required nd_plugin_api_version/nd_plugin_call");
    }
    u32 ver = fn_ver();
    if (ver != ND_PLUGIN_API_VERSION) {
        ndg_dl_close(lib);
        return ndg_send_err(req_id, ND_ERR_API_MISMATCH, "plugin API version mismatch");
    }

    slot->used = 1;
    ndg_copy_cstr(slot->name, sizeof(slot->name), name, strlen(name));
    ndg_copy_cstr(slot->path, sizeof(slot->path), path, strlen(path));
    slot->lib = lib;
    slot->fn_version = fn_ver;
    slot->fn_info = fn_info;
    slot->fn_call = fn_call;
    slot->fn_shutdown = fn_shut;

    char info_buf[NDG_INFO_CAP];
    u32 info_len = 0;
    if (fn_info) {
        info_buf[0] = 0;
        i32 irc = fn_info(info_buf, (u32)sizeof(info_buf));
        if (irc > 0) {
            info_len = (irc < (i32)sizeof(info_buf)) ? (u32)irc : (u32)(sizeof(info_buf) - 1);
        } else if (irc == 0 && info_buf[0]) {
            info_buf[sizeof(info_buf) - 1] = 0;
            info_len = (u32)strlen(info_buf);
        }
    }
    return ndg_send_resp(req_id, ND_OK, (const u8 *)info_buf, info_len, 0, 0);
}

static b32 ndg_handle_call(u32 req_id, const char *name, const char *op,
                           const u8 *body, u32 body_len) {
    NdgPluginSlot *slot = ndg_find_plugin(name);
    if (!slot) return ndg_send_err(req_id, ND_ERR_NOT_LOADED, "plugin not loaded");

    u32 out_len = 0;
    char err_buf[NDG_ERR_CAP];
    err_buf[0] = 0;

    g_active_req_id = req_id;
    ndg_copy_cstr(g_active_plugin, sizeof(g_active_plugin), name, strlen(name));
    ndg_copy_cstr(g_active_op, sizeof(g_active_op), op, strlen(op));
    g_in_call = 1;

    i32 rc = slot->fn_call(op, body, body_len, g_out_buf, (u32)NDG_OUT_BUF_CAP,
                           &out_len, err_buf, (u32)sizeof(err_buf));

    g_in_call = 0;
    if (out_len > (u32)NDG_OUT_BUF_CAP) out_len = (u32)NDG_OUT_BUF_CAP;
    err_buf[sizeof(err_buf) - 1] = 0;
    u32 err_len = (u32)strlen(err_buf);
    return ndg_send_resp(req_id, rc, g_out_buf, out_len, err_buf, err_len);
}

/* ---- Main RPC Loop ---- */

int main(void) {
    ndg_install_crash_handlers();

    g_out_buf = (u8 *)malloc((usize)NDG_OUT_BUF_CAP);
    if (!g_out_buf) return 1;

    for (;;) {
        NdgReqHdr hdr;
        if (!ndg_read_exact_raw((u8 *)&hdr, sizeof(hdr))) break;
        if (hdr.magic != (u32)NDG_MAGIC) {
            (void)ndg_send_err(hdr.req_id, ND_ERR_INVALID_ARG, "bad magic");
            break;
        }
        u64 total_payload = (u64)hdr.name_len + (u64)hdr.op_len + (u64)hdr.body_len;
        if (hdr.name_len >= NDG_NAME_CAP || hdr.op_len >= NDG_OP_CAP ||
            total_payload > (u64)NDG_MAX_MSG) {
            (void)ndg_send_err(hdr.req_id, ND_ERR_OVERFLOW, "request exceeds protocol limits");
            break;
        }

        char name[NDG_NAME_CAP];
        char op[NDG_OP_CAP];
        name[0] = 0;
        op[0] = 0;
        if (hdr.name_len > 0) {
            if (!ndg_read_exact_raw((u8 *)name, hdr.name_len)) break;
            name[hdr.name_len] = 0;
        }
        if (hdr.op_len > 0) {
            if (!ndg_read_exact_raw((u8 *)op, hdr.op_len)) break;
            op[hdr.op_len] = 0;
        }

        u8 *body = 0;
        if (hdr.body_len > 0) {
            body = (u8 *)malloc((usize)hdr.body_len + 1u);
            if (!body) {
                (void)ndg_send_err(hdr.req_id, ND_ERR_OVERFLOW, "out of memory");
                break;
            }
            if (!ndg_read_exact_raw(body, hdr.body_len)) {
                free(body);
                break;
            }
            body[hdr.body_len] = 0;
        }

        b32 ok = 1;
        if (hdr.kind == NDG_REQ_PING) {
            static const u8 kPong[] = "pong";
            ok = ndg_send_resp(hdr.req_id, ND_OK, kPong, 4u, 0, 0);
        } else if (hdr.kind == NDG_REQ_LOAD) {
            const char *path = body ? (const char *)body : "";
            ok = ndg_handle_load(hdr.req_id, name, path);
        } else if (hdr.kind == NDG_REQ_UNLOAD) {
            NdgPluginSlot *slot = ndg_find_plugin(name);
            if (!slot) {
                ok = ndg_send_err(hdr.req_id, ND_ERR_NOT_LOADED, "plugin not loaded");
            } else {
                ndg_unload_slot(slot);
                ok = ndg_send_resp(hdr.req_id, ND_OK, 0, 0, 0, 0);
            }
        } else if (hdr.kind == NDG_REQ_CALL) {
            ok = ndg_handle_call(hdr.req_id, name, op, body, hdr.body_len);
        } else if (hdr.kind == NDG_REQ_QUIT) {
            (void)ndg_send_resp(hdr.req_id, ND_OK, 0, 0, 0, 0);
            free(body);
            break;
        } else {
            ok = ndg_send_err(hdr.req_id, ND_ERR_UNKNOWN_OP, "unknown request kind");
        }

        free(body);
        if (!ok) break;
    }

    ndg_unload_all();
    free(g_out_buf);
    return 0;
}
