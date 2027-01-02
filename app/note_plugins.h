#pragma once

/*
 * app/note_plugins.h — Hybrid Plugin Manager (Pure C11).
 * Fuel-metered WASM VM (base/base_wasm.h) + isolated notedesk-guest C-FFI +
 * auto-compiled single-file .c plugins + 64-entry Error Log + Draw/Widget Stream.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe (heap-allocated NotePluginMgr).
 */

#include "app/note_ui.h"
#include "base/base_wasm.h"
#include "include/notedesk_plugin.h"

#ifdef _WIN32
#define NPLG_PATH_SEP  "\\"
#define NPLG_LIB_EXT   ".dll"
#else
#define NPLG_PATH_SEP  "/"
#define NPLG_LIB_EXT   ".so"
#endif

enum {
    NPLG_MAX_PLUGINS = 32, NPLG_MAX_ERRORS = 64, NPLG_NAME_CAP = 64, NPLG_RT_CAP = 16,
    NPLG_PHASE_CAP = 24, NPLG_ERR_MSG_CAP = 256, NPLG_MAX_DIR_ENTRIES = 128,
    NPLG_MAX_INI_BYTES = 64 * 1024, NPLG_MAX_WASM_BYTES = 4 * 1024 * 1024,
    NPLG_MAX_SRC_BYTES = 512 * 1024, NPLG_MAX_REPLY_BYTES = 4 * 1024 * 1024,
    NPLG_MAX_DOC_PAYLOAD = 1024 * 1024, NPLG_MAX_TRAPS_QUAR = 3, NPLG_DEF_FUEL_LIMIT = 2000000,
    NPLG_MIN_FUEL_LIMIT = 10000, NPLG_MAX_FUEL_LIMIT = 100000000, NPLG_WASM_MAX_PAGES = 64,
    NPLG_WASM_IO_BASE = 4096, NPLG_WASM_ALIGN = 8, NPLG_WASM_OUT_CAP = 65536,
    NPLG_WASM_ARGS_SIX = 6, NPLG_WASM_ARGS_FOUR = 4, NPLG_GUEST_TIMEOUT_MS = 3000,
    NPLG_PING_TIMEOUT_MS = 1500, NPLG_COMP_TIMEOUT_MS = 5000, NPLG_COMP_POLL_MS = 50,
    NPLG_COMP_LOG_CAP = 4096, NPLG_DISC_BUF_CAP = 256, NPLG_CC_ARGV_CAP = 12, NPLG_COMPILERS_COUNT = 3,
    NPLG_GUEST_ARGV_CAP = 3,
    NPLG_DRAW_HDR_BYTES = 16, NPLG_DRAW_MAX_OPS = 2048, NPLG_DRAW_MAX_CLIPS = 16,
    NPLG_DRAW_U32_BYTES = 4, NPLG_DRAW_MAX_THICK = 16, NPLG_DRAW_DEF_FPX = 12,
    NPLG_HEX_BUF_CAP = 20, NPLG_HEX_NIBBLES = 16, NPLG_HEX_SHIFT = 4, NPLG_HEX_MASK = 0xFu,
    NPLG_SHIFT_R = 24, NPLG_SHIFT_G = 16, NPLG_SHIFT_B = 8, NPLG_SAME_SEC_WIN = 1,
    NPLG_PLUG_PFX_LEN = 7, NPLG_REPL_PFX_LEN = 8, NPLG_INS_PFX_LEN = 7, NPLG_OVL_PFX_LEN = 8,
    NPLG_STATUS_TRIM_MAX = 160, NPLG_SEC_PFX_LEN = 7, NPLG_MS_PER_SEC = 1000,
    NPLG_ERR_COMPILE_TO = -2, NPLG_ERR_NO_CC = -3,
};
static const f64 NPLG_POLL_INTERVAL_SEC = 1.0;

typedef u8 NotePluginRuntime;
enum { NPLG_RT_WASM = 0, NPLG_RT_NATIVE = 1, NPLG_RT_CAUTO = 2 };
typedef u8 NotePluginState;
enum { NPLG_STATE_OK = 0, NPLG_STATE_DISABLED = 1, NPLG_STATE_QUARANTINED = 2, NPLG_STATE_ERROR = 3 };
typedef struct { u64 seq; i64 unix_sec; i32 code; char plugin_name[NPLG_NAME_CAP], runtime[NPLG_RT_CAP], phase[NPLG_PHASE_CAP], message[NPLG_ERR_MSG_CAP]; } NotePluginError;
typedef struct {
    b32 used, enabled, explicit_ini, guest_loaded;
    NotePluginRuntime runtime;
    NotePluginState state;
    char name[NPLG_NAME_CAP], src_path[PATH_CAP], bin_path[PATH_CAP];
    u64 fuel_limit, content_hash, call_count;
    i64 file_mtime, file_size;
    i32 consec_traps;
    WasmVm *wasm_vm;
} NotePluginSlot;
typedef struct {
    NotePluginSlot slots[NPLG_MAX_PLUGINS];
    NotePluginError errors[NPLG_MAX_ERRORS];
    i32 count, err_head, err_count;
    u64 next_err_seq, ini_hash, dir_sig;
    OS_Subproc guest;
    b32 guest_running, ini_loaded, initialized;
    u32 next_req_id;
    i64 ini_mtime, ini_size;
    f64 next_poll_sec;
} NotePluginMgr;
typedef struct { NoteApp *app; NotePluginSlot *slot; Arena *avoid; } NplgWasmHostCtx;

/* ---- Core Helpers & 64-Entry Structured Error Ring Buffer ---- */

static const char *nplg_rt_str(NotePluginRuntime rt) { return (rt == NPLG_RT_NATIVE) ? "native" : ((rt == NPLG_RT_CAUTO) ? "c-auto" : "wasm"); }
static const char *nplg_state_str(NotePluginState st) { return (st == NPLG_STATE_DISABLED) ? "disabled" : ((st == NPLG_STATE_QUARANTINED) ? "quarantined" : ((st == NPLG_STATE_ERROR) ? "error" : "ok")); }
static const NotePluginMgr *nplg_get_mgr_const(const NoteApp *app) { return (app && app->plugin_mgr) ? (const NotePluginMgr *)app->plugin_mgr : 0; }
static u32 nplg_align_up(u32 v, u32 a) { return (v + a - 1u) & ~(a - 1u); }
static b32 nplg_is_healthy_native(const NotePluginSlot *s) { return (s->used && s->enabled && s->state == NPLG_STATE_OK && s->runtime != NPLG_RT_WASM) ? 1 : 0; }
static b32 nplg_is_builtin_path(const char *path) { return (path && cstr_starts_with(path, "builtin:")) ? 1 : 0; }
static ArenaTemp nplg_scratch(Arena *avoid) {
    Arena *const conf[1] = { avoid };
    return scratch_begin(avoid ? conf : 0, avoid ? 1 : 0);
}
i32 note_plugins_error_count(const NoteApp *app) { return nplg_get_mgr_const(app) ? nplg_get_mgr_const(app)->err_count : 0; }
i32 note_plugins_count(const NoteApp *app) { return nplg_get_mgr_const(app) ? nplg_get_mgr_const(app)->count : 0; }

static NotePluginMgr *nplg_ensure_mgr(NoteApp *app) {
    if (!app) return 0;
    if (!app->plugin_mgr) app->plugin_mgr = os_mem_calloc(1u, sizeof(NotePluginMgr));
    return (NotePluginMgr *)app->plugin_mgr;
}
static NotePluginSlot *nplg_find_slot(NotePluginMgr *m, Str name) {
    if (!m || name.len <= 0) return 0;
    for (i32 i = 0; i < m->count; ++i)
        if (m->slots[i].used && str_eq_nocase(str_from_cstr(m->slots[i].name), name)) return &m->slots[i];
    return 0;
}
static void nplg_hex_u64(u64 v, char *out, isize cap) {
    static const char kHex[] = "0123456789abcdef";
    if (!out || cap <= NPLG_HEX_NIBBLES) return;
    for (i32 i = 0; i < NPLG_HEX_NIBBLES; ++i) out[i] = kHex[(v >> (u32)((NPLG_HEX_NIBBLES - 1 - i) * NPLG_HEX_SHIFT)) & (u64)NPLG_HEX_MASK];
    out[NPLG_HEX_NIBBLES] = 0;
}
static void nplg_sb_qstr(StrBuf *sb, const char *s) {
    sb_char(sb, '"');
    for (const char *p = s ? s : ""; *p; ++p) {
        if (*p == '\\' || *p == '"') sb_char(sb, '\\');
        sb_char(sb, (*p == '\r' || *p == '\n' || *p == '\t') ? ' ' : *p);
    }
    sb_char(sb, '"');
}
static void nplg_copy_clean(char *dst, isize cap, Str src) {
    if (!dst || cap <= 0) return;
    isize w = 0;
    for (isize i = 0; i < src.len && w + 1 < cap; ++i) {
        u8 ch = src.data[i];
        if (ch == '\r' || ch == '\n' || ch == '\t') {
            if (w > 0 && dst[w - 1] != ' ') dst[w++] = ' ';
        } else if (ch >= ASCII_SPACE) dst[w++] = (char)ch;
    }
    while (w > 0 && dst[w - 1] == ' ') w--;
    dst[w] = 0;
}
static b32 nplg_fail(NoteApp *app, const char *name, const char *rt, const char *phase,
                     i32 code, Str msg, char *err, isize err_cap) {
    note_plugins_record_error(app, str_from_cstr(name), str_from_cstr(rt), str_from_cstr(phase), code, msg);
    if (err && err_cap > 0) nplg_copy_clean(err, err_cap, msg);
    return 0;
}
static b32 nplg_classify_ext(Str fname, NotePluginRuntime *out_rt, Str *out_stem) {
    static const struct { const char *ext; NotePluginRuntime rt; } kExts[] = {
        { ".wasm", NPLG_RT_WASM }, { ".c", NPLG_RT_CAUTO }, { NPLG_LIB_EXT, NPLG_RT_NATIVE },
    };
    for (isize i = 0; i < countof(kExts); ++i) {
        Str ex = str_from_cstr(kExts[i].ext);
        if (fname.len > ex.len && str_ends_with_nocase(fname, ex)) {
            if (out_rt) *out_rt = kExts[i].rt;
            if (out_stem) *out_stem = str_slice(fname, 0, fname.len - ex.len);
            return 1;
        }
    }
    return 0;
}
static void nplg_get_exe_dir(char *out, isize cap) {
    if (!out || cap <= 0) return;
    out[0] = 0;
    if (!os_get_exe_path(out, cap)) return;
    const char *s1 = cstr_find_last_char(out, '/'), *s2 = cstr_find_last_char(out, '\\');
    const char *sep = (s1 && s2) ? ((s1 > s2) ? s1 : s2) : (s1 ? s1 : s2);
    out[(sep && sep > out) ? (sep - out) : 0] = 0;
}
void note_plugins_record_error(NoteApp *app, Str plugin_name, Str runtime, Str phase, i32 code, Str msg) {
    NotePluginMgr *m = nplg_ensure_mgr(app);
    if (!m) return;
    NotePluginError *e = &m->errors[m->err_head];
    mem_zero(e, sizeof(*e));
    e->seq = ++m->next_err_seq;
    e->unix_sec = os_unix_time_sec();
    e->code = code;
    nplg_copy_clean(e->plugin_name, NPLG_NAME_CAP, plugin_name.len > 0 ? plugin_name : STR("mgr"));
    nplg_copy_clean(e->runtime, NPLG_RT_CAP, runtime.len > 0 ? runtime : STR("mgr"));
    nplg_copy_clean(e->phase, NPLG_PHASE_CAP, phase.len > 0 ? phase : STR("error"));
    nplg_copy_clean(e->message, NPLG_ERR_MSG_CAP, msg.len > 0 ? msg : STR("unknown error"));
    m->err_head = (m->err_head + 1) % NPLG_MAX_ERRORS;
    if (m->err_count < NPLG_MAX_ERRORS) m->err_count++;
}
void note_plugins_clear_errors(NoteApp *app) {
    NotePluginMgr *m = nplg_ensure_mgr(app);
    if (!m) return;
    mem_zero(m->errors, sizeof(m->errors));
    m->err_head = 0;
    m->err_count = 0;
}
void note_plugins_format_errors(const NoteApp *app, StrBuf *out) {
    const NotePluginMgr *m = nplg_get_mgr_const(app);
    if (!m || !out || m->err_count <= 0) return;
    for (i32 k = 0; k < m->err_count; ++k) {
        const NotePluginError *e = &m->errors[(m->err_head - 1 - k + NPLG_MAX_ERRORS * 2) % NPLG_MAX_ERRORS];
        sb_fmt(out, "ERROR %llu time=%lld plugin=%s runtime=%s phase=%s code=%d msg=",
               (u64)e->seq, (i64)e->unix_sec, e->plugin_name, e->runtime, e->phase, e->code);
        nplg_sb_qstr(out, e->message);
        sb_char(out, '\n');
    }
}
void note_plugins_format_list(const NoteApp *app, StrBuf *out) {
    const NotePluginMgr *m = nplg_get_mgr_const(app);
    if (!m || !out) return;
    for (i32 i = 0; i < m->count; ++i) {
        const NotePluginSlot *p = &m->slots[i];
        if (!p->used) continue;
        sb_fmt(out, "PLUGIN %d name=%s runtime=%s state=%s enabled=%d traps=%d calls=%llu path=",
               i, p->name, nplg_rt_str(p->runtime), nplg_state_str(p->state),
               p->enabled ? 1 : 0, p->consec_traps, (u64)p->call_count);
        nplg_sb_qstr(out, p->src_path);
        sb_char(out, '\n');
    }
}

/* ---- Fuel-Metered WASM Runtime (base/base_wasm.h) ---- */

static void nplg_wasm_unload(NotePluginSlot *p) {
    if (!p || !p->wasm_vm) return;
    wasm_vm_free(p->wasm_vm);
    os_mem_free(p->wasm_vm);
    p->wasm_vm = 0;
}
static WasmErr nplg_wasm_host_log(WasmVm *vm, void *user_ctx, const WasmVal *args,
                                  i32 argc, WasmVal *rets, i32 retc) {
    (void)rets;
    (void)retc;
    NplgWasmHostCtx *hc = (NplgWasmHostCtx *)user_ctx;
    if (!vm || !hc || !hc->app || argc < 2 || args[1].u == 0u) return WASM_OK;
    u32 len = (args[1].u >= NPLG_ERR_MSG_CAP) ? (NPLG_ERR_MSG_CAP - 1u) : args[1].u;
    ArenaTemp sc = nplg_scratch(hc->avoid);
    char *msg = arena_push(sc.arena, char, NPLG_ERR_MSG_CAP);
    if (wasm_vm_mem_read(vm, args[0].u, msg, (usize)len)) {
        msg[len] = 0;
        note_app_set_status(hc->app, msg);
    }
    scratch_end(sc);
    return WASM_OK;
}
static b32 nplg_read_and_hash(const char *path, isize max_b, u8 **out_b, isize *out_n, u64 *out_h) {
    u8 *b = 0;
    isize n = 0;
    if (!os_fs_read_file(path, max_b, &b, &n) || !b || n <= 0) {
        os_mem_free(b);
        return 0;
    }
    if (out_h) *out_h = hash64_bytes(b, n);
    if (out_b) *out_b = b;
    else os_mem_free(b);
    if (out_n) *out_n = n;
    return 1;
}
static b32 nplg_wasm_load(NoteApp *app, NotePluginSlot *p, char *err, isize err_cap) {
    nplg_wasm_unload(p);
    u8 *bytes = 0;
    isize len = 0;
    if (!nplg_read_and_hash(p->src_path, NPLG_MAX_WASM_BYTES, &bytes, &len, &p->content_hash)) {
        p->state = NPLG_STATE_ERROR;
        return nplg_fail(app, p->name, "wasm", "load", -1, STR("failed to read .wasm file"), err, err_cap);
    }
    WasmVm *vm = (WasmVm *)os_mem_calloc(1u, sizeof(WasmVm));
    WasmErr we = vm ? wasm_vm_load(vm, bytes, len, NPLG_WASM_MAX_PAGES) : (WasmErr)WASM_ERR_OOM;
    os_mem_free(bytes);
    if (we != WASM_OK) {
        const char *ms = (vm && vm->err_msg[0]) ? vm->err_msg : wasm_err_str(we);
        (void)nplg_fail(app, p->name, "wasm", "load", (i32)we, str_from_cstr(ms), err, err_cap);
        if (vm) wasm_vm_free(vm);
        os_mem_free(vm);
        p->state = NPLG_STATE_ERROR;
        return 0;
    }
    p->wasm_vm = vm;
    p->state = p->enabled ? NPLG_STATE_OK : NPLG_STATE_DISABLED;
    return 1;
}
static b32 nplg_wasm_call(NoteApp *app, NotePluginSlot *p, Str op, Str payload,
                          Arena *out_arena, Str *out_reply, char *err, isize err_cap) {
    if (!p->wasm_vm && !nplg_wasm_load(app, p, err, err_cap)) return 0;
    WasmVm *vm = p->wasm_vm;
    NplgWasmHostCtx hctx = { app, p, out_arena };
    (void)wasm_vm_bind_host(vm, STR("env"), STR("nd_log"), nplg_wasm_host_log, &hctx);
    (void)wasm_vm_bind_host(vm, STR("notedesk"), STR("log"), nplg_wasm_host_log, &hctx);
    i32 fn_idx = wasm_vm_find_export_func(vm, STR("nd_plugin_call"));
    if (fn_idx < 0) fn_idx = wasm_vm_find_export_func(vm, STR("call"));
    if (fn_idx < 0) fn_idx = wasm_vm_find_export_func(vm, STR("run"));
    if (fn_idx < 0) return nplg_fail(app, p->name, "wasm", "call", (i32)WASM_ERR_BAD_EXPORT, STR("missing exported nd_plugin_call/call/run"), err, err_cap);
    u32 op_ptr = NPLG_WASM_IO_BASE, op_len = (u32)isize_max(0, op.len);
    u32 in_ptr = nplg_align_up(op_ptr + op_len + 1u, NPLG_WASM_ALIGN), in_len = (u32)isize_max(0, payload.len);
    u32 out_ptr = nplg_align_up(in_ptr + in_len + 1u, NPLG_WASM_ALIGN), out_cap = NPLG_WASM_OUT_CAP;
    if ((usize)out_ptr + (usize)out_cap > vm->mem_size) out_cap = (vm->mem_size > (usize)out_ptr) ? (u32)(vm->mem_size - (usize)out_ptr) : 0u;
    u8 zero_b = 0u;
    if ((op_len > 0u && !wasm_vm_mem_write(vm, op_ptr, op.data, (usize)op_len)) ||
        !wasm_vm_mem_write(vm, op_ptr + op_len, &zero_b, 1u) ||
        (in_len > 0u && !wasm_vm_mem_write(vm, in_ptr, payload.data, (usize)in_len))) {
        return nplg_fail(app, p->name, "wasm", "call", (i32)WASM_ERR_OOB_MEMORY, STR("payload exceeds wasm memory"), err, err_cap);
    }
    WasmVal args[NPLG_WASM_ARGS_SIX] = { { .u = op_ptr }, { .u = op_len }, { .u = in_ptr },
                                         { .u = in_len }, { .u = out_ptr }, { .u = out_cap } };
    WasmVal ret = {0};
    u64 fuel = (p->fuel_limit >= NPLG_MIN_FUEL_LIMIT) ? p->fuel_limit : (u64)NPLG_DEF_FUEL_LIMIT;
    WasmErr we = wasm_vm_call(vm, fn_idx, fuel, args, NPLG_WASM_ARGS_SIX, &ret, 1);
    if (we == WASM_ERR_BAD_ARGS) we = wasm_vm_call(vm, fn_idx, fuel, &args[2], NPLG_WASM_ARGS_FOUR, &ret, 1);
    if (we != WASM_OK) {
        ArenaTemp sc = nplg_scratch(out_arena);
        char *m = arena_push(sc.arena, char, NPLG_ERR_MSG_CAP);
        cstr_fmt(m, NPLG_ERR_MSG_CAP, "%s (trap_func=%d trap_pc=%u)",
                 vm->err_msg[0] ? vm->err_msg : wasm_err_str(we), vm->trap_func, vm->trap_pc);
        (void)nplg_fail(app, p->name, "wasm", "trap", (i32)we, str_from_cstr(m), err, err_cap);
        scratch_end(sc);
        nplg_wasm_unload(p);
        if (++p->consec_traps >= NPLG_MAX_TRAPS_QUAR) p->state = NPLG_STATE_QUARANTINED;
        return 0;
    }
    if (ret.i < 0 || (u32)ret.i > out_cap) return nplg_fail(app, p->name, "wasm", "call", ret.i, STR("invalid wasm reply length"), err, err_cap);
    if (out_reply) {
        if (ret.i > 0 && out_arena) {
            u8 *dst = arena_push_raw(out_arena, u8, (isize)ret.i + 1);
            if (!wasm_vm_mem_read(vm, out_ptr, dst, (usize)ret.i)) return nplg_fail(app, p->name, "wasm", "call", -1, STR("failed reading wasm output"), err, err_cap);
            dst[ret.i] = 0;
            *out_reply = str_make(dst, (isize)ret.i);
        } else *out_reply = STR_EMPTY;
    }
    p->consec_traps = 0;
    p->call_count++;
    return 1;
}

/* ---- Auto-Compile Single-File .c Plugins (<cache_dir>/plugins/<name>_<hex>.so|.dll) ---- */

static b32 nplg_drain_proc(OS_Subproc *proc, char *log, isize cap, isize *io_len,
                           f64 deadline, i32 *out_exit, b32 *out_timed_out) {
    u8 disc[NPLG_DISC_BUF_CAP];
    for (b32 draining = 0;;) {
        isize got = 0;
        if (*io_len + 1 < cap) {
            got = os_subproc_read_avail(proc, (u8 *)(log + *io_len), cap - 1 - *io_len,
                                        draining ? 0 : NPLG_COMP_POLL_MS);
            if (got > 0) *io_len += got;
        } else {
            got = os_subproc_read_avail(proc, disc, (isize)sizeof(disc),
                                        draining ? 0 : NPLG_COMP_POLL_MS);
        }
        if (draining) {
            if (got <= 0) return 1;
            continue;
        }
        if (!os_subproc_is_alive(proc, out_exit)) draining = 1;
        else if (os_now_sec() >= deadline) {
            *out_timed_out = 1;
            return 0;
        }
    }
}
static b32 nplg_compile_c_plugin(NoteApp *app, NotePluginSlot *p, Arena *avoid, char *err, isize err_cap) {
    if (!nplg_read_and_hash(p->src_path, NPLG_MAX_SRC_BYTES, 0, 0, &p->content_hash)) {
        p->state = NPLG_STATE_ERROR;
        return nplg_fail(app, p->name, "c-auto", "compile", -1, STR("failed to read .c source"), err, err_cap);
    }
    ArenaTemp sc = nplg_scratch(avoid);
    char *cdir = arena_push(sc.arena, char, PATH_CAP), *binp = arena_push(sc.arena, char, PATH_CAP);
    char hex[NPLG_HEX_BUF_CAP];
    nplg_hex_u64(p->content_hash, hex, (isize)sizeof(hex));
    cstr_fmt(cdir, PATH_CAP, "%s" NPLG_PATH_SEP "plugins", app->cache_dir[0] ? app->cache_dir : app->config_dir);
    os_fs_mkdir_p(cdir);
    cstr_fmt(binp, PATH_CAP, "%s" NPLG_PATH_SEP "%s_%s" NPLG_LIB_EXT, cdir, p->name, hex);
    i64 bsz = 0;
    b32 bdir = 0;
    if (os_fs_stat(binp, &bsz, 0, &bdir) && !bdir && bsz > 0) {
        cstr_copy_cstr(p->bin_path, PATH_CAP, binp);
        scratch_end(sc);
        return 1;
    }
    char *ed = arena_push(sc.arena, char, PATH_CAP), *i1 = arena_push(sc.arena, char, PATH_CAP), *i2 = arena_push(sc.arena, char, PATH_CAP);
    nplg_get_exe_dir(ed, PATH_CAP);
    cstr_fmt(i1, PATH_CAP, ed[0] ? "-I%s" NPLG_PATH_SEP ".." NPLG_PATH_SEP "include" : "-Iinclude", ed);
    cstr_fmt(i2, PATH_CAP, ed[0] ? "-I%s" NPLG_PATH_SEP "include" : "-I.", ed);
    static const char *const kCC[NPLG_COMPILERS_COUNT] = { "cc", "clang", "gcc" };
    char *log = arena_push_raw(sc.arena, char, NPLG_COMP_LOG_CAP);
    isize log_len = 0;
    b32 spawned = 0, timed_out = 0;
    i32 ex = -1;
    for (i32 ci = 0; ci < NPLG_COMPILERS_COUNT; ++ci) {
        const char *argv[NPLG_CC_ARGV_CAP] = {
            kCC[ci], "-shared",
#ifndef _WIN32
            "-fPIC",
#endif
            "-O2", i1, i2, p->src_path, "-o", binp, 0,
        };
        OS_Subproc proc = {0};
        if (!os_subproc_spawn_ex(kCC[ci], argv, 0, &proc)) continue;
        spawned = 1;
        os_subproc_close_stdin(&proc);
        (void)nplg_drain_proc(&proc, log, NPLG_COMP_LOG_CAP, &log_len,
                              os_now_sec() + (f64)NPLG_COMP_TIMEOUT_MS / (f64)NPLG_MS_PER_SEC, &ex, &timed_out);
        os_subproc_kill(&proc);
        break;
    }
    log[log_len] = 0;
    b32 ok = (spawned && !timed_out && ex == 0 && os_fs_stat(binp, &bsz, 0, &bdir) && !bdir && bsz > 0) ? 1 : 0;
    if (ok) cstr_copy_cstr(p->bin_path, PATH_CAP, binp);
    else {
        p->state = NPLG_STATE_ERROR;
        i32 ec = !spawned ? NPLG_ERR_NO_CC : (timed_out ? NPLG_ERR_COMPILE_TO : ex);
        Str em = !spawned ? STR("no C compiler found")
               : (timed_out ? STR("C plugin compile timed out after 5s")
                            : (log_len > 0 ? str_make(log, log_len) : STR("C plugin compile failed")));
        (void)nplg_fail(app, p->name, "c-auto", "compile", ec, em, err, err_cap);
    }
    scratch_end(sc);
    return ok;
}

/* ---- Isolated Shared notedesk-guest Subprocess Runtime ---- */

static void nplg_guest_kill_all(NotePluginMgr *m) {
    if (!m) return;
    if (m->guest_running) {
        os_subproc_kill(&m->guest);
        m->guest_running = 0;
    }
    for (i32 i = 0; i < m->count; ++i) m->slots[i].guest_loaded = 0;
}
static b32 nplg_guest_read_blob(OS_Subproc *proc, u32 len, i32 timeout_ms, Arena *a, Str *out) {
    if (out) *out = STR_EMPTY;
    if (len == 0u) return 1;
    u8 *buf = a ? arena_push_raw(a, u8, (isize)len + 1) : 0;
    if (!buf || os_subproc_read_exact(proc, buf, (isize)len, timeout_ms) != (isize)len) return 0;
    buf[len] = 0;
    if (out) *out = str_make(buf, (isize)len);
    return 1;
}
static b32 nplg_guest_rpc(NotePluginMgr *m, u32 kind, Str name, Str op, Str body, i32 timeout_ms,
                          Arena *body_a, Arena *err_a, NdgRespHdr *out_hdr, Str *out_body, Str *out_err, b32 *out_tfail) {
    if (out_tfail) *out_tfail = 0;
    if (out_body) *out_body = STR_EMPTY;
    if (out_err) *out_err = STR_EMPTY;
    NdgReqHdr req = { (u32)NDG_MAGIC, m ? ++m->next_req_id : 0u, kind, (u32)isize_max(0, name.len),
                      (u32)isize_max(0, op.len), (u32)isize_max(0, body.len) };
    NdgRespHdr resp = {0};
    b32 ok = m && m->guest_running &&
             os_subproc_write_all(&m->guest, (const u8 *)&req, (isize)sizeof(req), timeout_ms) &&
             (req.name_len == 0u || os_subproc_write_all(&m->guest, name.data, (isize)req.name_len, timeout_ms)) &&
             (req.op_len == 0u || os_subproc_write_all(&m->guest, op.data, (isize)req.op_len, timeout_ms)) &&
             (req.body_len == 0u || os_subproc_write_all(&m->guest, body.data, (isize)req.body_len, timeout_ms)) &&
             os_subproc_read_exact(&m->guest, (u8 *)&resp, (isize)sizeof(resp), timeout_ms) == (isize)sizeof(resp) &&
             resp.magic == (u32)NDG_MAGIC && resp.body_len <= (u32)NPLG_MAX_REPLY_BYTES &&
             resp.err_len <= (u32)NPLG_COMP_LOG_CAP &&
             nplg_guest_read_blob(&m->guest, resp.body_len, timeout_ms, body_a, out_body) &&
             nplg_guest_read_blob(&m->guest, resp.err_len, timeout_ms, err_a ? err_a : body_a, out_err);
    if (!ok && out_tfail) *out_tfail = 1;
    if (ok && out_hdr) *out_hdr = resp;
    return ok;
}
static b32 nplg_guest_ensure(NoteApp *app, NotePluginMgr *m, Arena *avoid, char *err, isize err_cap) {
    if (!m) return 0;
    if (m->guest_running && os_subproc_is_alive(&m->guest, 0)) return 1;
    nplg_guest_kill_all(m);
    ArenaTemp sc = nplg_scratch(avoid);
    char *gp = arena_push(sc.arena, char, PATH_CAP);
    b32 got_exe = (os_get_exe_path(gp, PATH_CAP) && gp[0]) ? 1 : 0;
    const char *argv[NPLG_GUEST_ARGV_CAP] = { gp, "--guest-mode", 0 };
    b32 ok = got_exe && os_subproc_spawn(gp, argv, &m->guest);
    if (ok) {
        m->guest_running = 1;
        NdgRespHdr resp = {0};
        b32 tfail = 0;
        ok = nplg_guest_rpc(m, NDG_REQ_PING, STR_EMPTY, STR_EMPTY, STR_EMPTY, NPLG_PING_TIMEOUT_MS,
                            sc.arena, sc.arena, &resp, 0, 0, &tfail) && !tfail && resp.status == ND_OK;
        if (!ok) {
            nplg_guest_kill_all(m);
            (void)nplg_fail(app, "guest", "native", "ping", resp.status, STR("embedded guest failed ping"), err, err_cap);
        }
    } else (void)nplg_fail(app, "guest", "native", "spawn", -1, STR("failed to spawn embedded guest"), err, err_cap);
    scratch_end(sc);
    return ok;
}
static b32 nplg_guest_load_slot(NoteApp *app, NotePluginMgr *m, NotePluginSlot *p, Arena *avoid, char *err, isize err_cap) {
    if (!p || !p->enabled || p->state == NPLG_STATE_QUARANTINED) return 0;
    if (p->runtime == NPLG_RT_CAUTO && !nplg_compile_c_plugin(app, p, avoid, err, err_cap)) return 0;
    if (p->runtime == NPLG_RT_NATIVE) cstr_copy_cstr(p->bin_path, PATH_CAP, p->src_path);
    if (!p->bin_path[0] || !nplg_guest_ensure(app, m, avoid, err, err_cap)) return 0;
    ArenaTemp sc = nplg_scratch(avoid);
    NdgRespHdr resp = {0};
    Str rerr = STR_EMPTY;
    b32 tfail = 0;
    b32 ok = nplg_guest_rpc(m, NDG_REQ_LOAD, str_from_cstr(p->name), STR_EMPTY, str_from_cstr(p->bin_path),
                            NPLG_GUEST_TIMEOUT_MS, sc.arena, sc.arena, &resp, 0, &rerr, &tfail) && !tfail && resp.status == ND_OK;
    if (!ok) {
        (void)nplg_fail(app, p->name, nplg_rt_str(p->runtime), "load", tfail ? ND_ERR_LOAD_FAIL : resp.status,
                        rerr.len > 0 ? rerr : STR("failed to load native plugin in guest"), err, err_cap);
        if (tfail) nplg_guest_kill_all(m);
    }
    p->guest_loaded = ok;
    p->state = ok ? NPLG_STATE_OK : NPLG_STATE_ERROR;
    scratch_end(sc);
    return ok;
}
static void nplg_guest_respawn_healthy(NoteApp *app, NotePluginMgr *m, Arena *avoid) {
    b32 any_native = 0;
    for (i32 i = 0; i < m->count; ++i) any_native |= nplg_is_healthy_native(&m->slots[i]);
    if (!any_native || !nplg_guest_ensure(app, m, avoid, 0, 0)) return;
    for (i32 i = 0; i < m->count; ++i)
        if (nplg_is_healthy_native(&m->slots[i])) (void)nplg_guest_load_slot(app, m, &m->slots[i], avoid, 0, 0);
}
static b32 nplg_guest_call(NoteApp *app, NotePluginMgr *m, NotePluginSlot *p, Str op, Str payload,
                           Arena *out_arena, Str *out_reply, char *err, isize err_cap) {
    if ((!p->guest_loaded || !m->guest_running) && !nplg_guest_load_slot(app, m, p, out_arena, err, err_cap)) return 0;
    ArenaTemp sc = nplg_scratch(out_arena);
    NdgRespHdr resp = {0};
    Str rbody = STR_EMPTY, rerr = STR_EMPTY;
    b32 tfail = 0;
    b32 ok = nplg_guest_rpc(m, NDG_REQ_CALL, str_from_cstr(p->name), op, payload, NPLG_GUEST_TIMEOUT_MS,
                            (out_reply && out_arena) ? out_arena : sc.arena, sc.arena, &resp, &rbody, &rerr, &tfail);
    if (!ok || tfail || resp.status == ND_ERR_CRASHED) {
        i32 ex = 0;
        b32 alive = (!tfail && resp.status == ND_ERR_CRASHED) ? 0 : os_subproc_is_alive(&m->guest, &ex);
        nplg_guest_kill_all(m);
        p->state = NPLG_STATE_QUARANTINED;
        p->consec_traps = NPLG_MAX_TRAPS_QUAR;
        (void)nplg_fail(app, p->name, nplg_rt_str(p->runtime), alive ? "timeout" : "crash",
                        resp.status == ND_ERR_CRASHED ? ND_ERR_CRASHED : (alive ? ND_ERR_TIMEOUT : (ex ? ex : ND_ERR_CRASHED)),
                        rerr.len > 0 ? rerr : (alive ? STR("native plugin timed out") : STR("native plugin crashed guest")),
                        err, err_cap);
        nplg_guest_respawn_healthy(app, m, out_arena);
        ok = 0;
    } else if (resp.status != ND_OK) {
        ok = nplg_fail(app, p->name, nplg_rt_str(p->runtime), "call", resp.status,
                       rerr.len > 0 ? rerr : STR("plugin returned error"), err, err_cap);
    } else {
        if (out_reply) *out_reply = rbody;
        p->consec_traps = 0;
        p->call_count++;
    }
    scratch_end(sc);
    return ok;
}

/* ---- Discovery: <config_dir>/plugins.ini & Auto-Scan <config_dir>/plugins/ ---- */

static void nplg_slot_unload(NotePluginMgr *m, NotePluginSlot *p, Arena *avoid) {
    if (!p) return;
    nplg_wasm_unload(p);
    if (p->guest_loaded && m && m->guest_running) {
        ArenaTemp sc = nplg_scratch(avoid);
        (void)nplg_guest_rpc(m, NDG_REQ_UNLOAD, str_from_cstr(p->name), STR_EMPTY, STR_EMPTY, NPLG_PING_TIMEOUT_MS, sc.arena, sc.arena, 0, 0, 0, 0);
        scratch_end(sc);
    }
    p->guest_loaded = 0;
}
static NotePluginSlot *nplg_upsert_slot(NotePluginMgr *m, Str name, const char *path, NotePluginRuntime rt,
                                        b32 enabled, u64 fuel, b32 from_ini, b32 *seen_flags, Arena *avoid) {
    if (!m || name.len <= 0 || !path || !path[0]) return 0;
    for (i32 i = 0; i < m->count; ++i) {
        NotePluginSlot *s = &m->slots[i];
        if (!s->used || !str_eq_nocase(str_from_cstr(s->name), name)) continue;
        if (seen_flags) seen_flags[i] = 1;
        if (!cstr_eq(s->src_path, path) || s->runtime != rt) {
            nplg_slot_unload(m, s, avoid);
            cstr_copy_cstr(s->src_path, PATH_CAP, path);
            s->bin_path[0] = 0;
            s->runtime = rt;
            s->file_mtime = s->file_size = 0;
            s->content_hash = 0;
        }
        if (from_ini) {
            s->explicit_ini = 1;
            s->enabled = enabled;
            if (fuel >= NPLG_MIN_FUEL_LIMIT) s->fuel_limit = fuel;
            if (!s->enabled) s->state = NPLG_STATE_DISABLED;
            else if (s->state == NPLG_STATE_DISABLED) s->state = NPLG_STATE_OK;
        }
        return s;
    }
    if (m->count >= NPLG_MAX_PLUGINS) return 0;
    i32 idx = m->count++;
    NotePluginSlot *s = &m->slots[idx];
    *s = (NotePluginSlot){
        .used = 1, .runtime = rt, .enabled = enabled, .explicit_ini = from_ini,
        .fuel_limit = (fuel >= NPLG_MIN_FUEL_LIMIT) ? fuel : (u64)NPLG_DEF_FUEL_LIMIT,
        .state = enabled ? NPLG_STATE_OK : NPLG_STATE_DISABLED,
    };
    cstr_copy(s->name, NPLG_NAME_CAP, name);
    cstr_copy_cstr(s->src_path, PATH_CAP, path);
    if (seen_flags) seen_flags[idx] = 1;
    return s;
}
static void nplg_parse_ini_entry(const NoteApp *app, NotePluginMgr *m, Str sec_name, Str path_s,
                                 b32 enabled, u64 fuel, b32 *seen_flags, Arena *avoid) {
    if (sec_name.len <= 0 || path_s.len <= 0) return;
    ArenaTemp sc = nplg_scratch(avoid);
    char *full = arena_push(sc.arena, char, PATH_CAP);
    b32 is_abs = (path_s.data[0] == '/' || path_s.data[0] == '\\' || (path_s.len >= 2 && ascii_is_alpha(path_s.data[0]) && path_s.data[1] == ':'));
    if (is_abs) cstr_copy(full, PATH_CAP, path_s);
    else {
        cstr_fmt(full, PATH_CAP, "%s" NPLG_PATH_SEP "plugins" NPLG_PATH_SEP "%.*s", app->config_dir, (i32)path_s.len, path_s.cdata);
        if (!os_fs_stat(full, 0, 0, 0)) cstr_fmt(full, PATH_CAP, "%s" NPLG_PATH_SEP "%.*s", app->config_dir, (i32)path_s.len, path_s.cdata);
    }
    NotePluginRuntime rt = NPLG_RT_WASM;
    if (nplg_classify_ext(str_from_cstr(full), &rt, 0)) (void)nplg_upsert_slot(m, sec_name, full, rt, enabled, fuel, 1, seen_flags, avoid);
    scratch_end(sc);
}
static void nplg_parse_plugins_ini(const NoteApp *app, NotePluginMgr *m, Str raw, b32 *seen_flags, Arena *avoid) {
    Str sec = STR_EMPTY, path_s = STR_EMPTY;
    b32 enabled = 1;
    u64 fuel = NPLG_DEF_FUEL_LIMIT;
    for (Str rem = raw; rem.len > 0;) {
        Cut lc = str_cut(rem, '\n');
        Str ln = str_trim(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        if (ln.len == 0 || ln.data[0] == '#' || ln.data[0] == ';') continue;
        if (ln.data[0] == '[' && ln.data[ln.len - 1] == ']') {
            nplg_parse_ini_entry(app, m, sec, path_s, enabled, fuel, seen_flags, avoid);
            sec = str_trim(str_slice(ln, 1, ln.len - 1));
            if (str_starts_with_nocase(sec, STR("plugin:")) || str_starts_with_nocase(sec, STR("plugin "))) sec = str_trim(str_slice(sec, NPLG_SEC_PFX_LEN, sec.len));
            path_s = STR_EMPTY;
            enabled = 1;
            fuel = NPLG_DEF_FUEL_LIMIT;
            continue;
        }
        Cut kv = str_cut(ln, '=');
        if (!kv.ok || sec.len <= 0) continue;
        Str k = str_trim(kv.head), v = str_trim(kv.tail);
        i64 iv = 0;
        if (str_eq_nocase(k, STR("path"))) path_s = v;
        else if (str_eq_nocase(k, STR("enabled"))) {
            if (str_eq_nocase(v, STR("true")) || str_eq_nocase(v, STR("yes"))) enabled = 1;
            else if (str_eq_nocase(v, STR("false")) || str_eq_nocase(v, STR("no"))) enabled = 0;
            else if (str_parse_i64(v, &iv)) enabled = (iv != 0) ? 1 : 0;
        } else if (str_eq_nocase(k, STR("fuel")) && str_parse_i64(v, &iv)) fuel = (u64)i64_clamp(NPLG_MIN_FUEL_LIMIT, iv, NPLG_MAX_FUEL_LIMIT);
    }
    nplg_parse_ini_entry(app, m, sec, path_s, enabled, fuel, seen_flags, avoid);
}
static b32 nplg_sync_slot_file(NoteApp *app, NotePluginMgr *m, NotePluginSlot *s, b32 force, Arena *avoid) {
    if (!s || !s->used || !s->enabled || s->state == NPLG_STATE_QUARANTINED) return 0;
    if (nplg_is_builtin_path(s->src_path)) {
        cstr_copy_cstr(s->bin_path, PATH_CAP, s->src_path);
        if (m->guest_running && (force || !s->guest_loaded)) return nplg_guest_load_slot(app, m, s, avoid, 0, 0);
        s->state = NPLG_STATE_OK;
        return 1;
    }
    i64 sz = 0, mt = 0;
    b32 is_dir = 0;
    if (!os_fs_stat(s->src_path, &sz, &mt, &is_dir) || is_dir) {
        nplg_slot_unload(m, s, avoid);
        s->state = NPLG_STATE_ERROR;
        return 0;
    }
    b32 same = (!force && s->file_mtime == mt && s->file_size == sz && (s->wasm_vm || s->guest_loaded || s->bin_path[0]));
    if (same && os_unix_time_sec() > mt + NPLG_SAME_SEC_WIN) return 0;
    s->file_mtime = mt;
    s->file_size = sz;
    if (s->runtime == NPLG_RT_WASM) return nplg_wasm_load(app, s, 0, 0);
    if (s->runtime == NPLG_RT_CAUTO) {
        u64 old_h = s->content_hash;
        if (!nplg_compile_c_plugin(app, s, avoid, 0, 0)) return 0;
        if (s->guest_loaded && (force || s->content_hash != old_h)) return nplg_guest_load_slot(app, m, s, avoid, 0, 0);
        s->state = NPLG_STATE_OK;
        return 1;
    }
    if (m->guest_running && (force || !s->guest_loaded)) return nplg_guest_load_slot(app, m, s, avoid, 0, 0);
    cstr_copy_cstr(s->bin_path, PATH_CAP, s->src_path);
    s->state = NPLG_STATE_OK;
    return 1;
}
static b32 nplg_rescan(NoteApp *app, NotePluginMgr *m, b32 force, Arena *avoid) {
    if (!app || !m || app->no_config || !app->config_dir[0]) return 0;
    ArenaTemp sc = nplg_scratch(avoid);
    char *ini_path = arena_push(sc.arena, char, PATH_CAP), *dir_path = arena_push(sc.arena, char, PATH_CAP);
    cstr_fmt(ini_path, PATH_CAP, "%s" NPLG_PATH_SEP "plugins.ini", app->config_dir);
    cstr_fmt(dir_path, PATH_CAP, "%s" NPLG_PATH_SEP "plugins", app->config_dir);
    b32 changed = 0, idir = 0, ddir = 0;
    b32 *seen = arena_push(sc.arena, b32, NPLG_MAX_PLUGINS);
    i64 isz = 0, imt = 0;
    if (os_fs_stat(ini_path, &isz, &imt, &idir) && !idir) {
        u8 *ini_data = 0;
        isize ini_len = 0;
        u64 ih = 0u;
        if (nplg_read_and_hash(ini_path, NPLG_MAX_INI_BYTES, &ini_data, &ini_len, &ih)) {
            changed |= (!m->ini_loaded || ih != m->ini_hash) ? 1 : 0;
            m->ini_mtime = imt;
            m->ini_size = isz;
            m->ini_hash = ih;
            m->ini_loaded = 1;
            nplg_parse_plugins_ini(app, m, str_make(ini_data, ini_len), seen, avoid);
            os_mem_free(ini_data);
        }
    } else if (m->ini_loaded) {
        m->ini_loaded = 0;
        m->ini_hash = 0;
        changed = 1;
    }
    u64 dsig = 0u;
    if (os_fs_stat(dir_path, 0, 0, &ddir) && ddir) {
        OS_DirEntry *ents = arena_push(sc.arena, OS_DirEntry, NPLG_MAX_DIR_ENTRIES);
        isize n = os_fs_list_dir(dir_path, ents, NPLG_MAX_DIR_ENTRIES);
        char *fpath = arena_push(sc.arena, char, PATH_CAP);
        for (isize i = 0; i < n; ++i) {
            if (ents[i].is_dir) continue;
            Str fn = str_from_cstr(ents[i].name), stem = STR_EMPTY;
            NotePluginRuntime rt = NPLG_RT_WASM;
            if (!nplg_classify_ext(fn, &rt, &stem) || stem.len <= 0) continue;
            dsig ^= hash64_bytes(fn.data, fn.len) ^ (u64)ents[i].mtime_sec ^ ((u64)ents[i].size << 1);
            cstr_fmt(fpath, PATH_CAP, "%s" NPLG_PATH_SEP "%s", dir_path, ents[i].name);
            (void)nplg_upsert_slot(m, stem, fpath, rt, 1, NPLG_DEF_FUEL_LIMIT, 0, seen, avoid);
        }
    }
    if (dsig != m->dir_sig) changed = 1;
    m->dir_sig = dsig;
    i32 dst = 0;
    for (i32 i = 0; i < m->count; ++i) {
        if (!seen[i] && nplg_is_builtin_path(m->slots[i].src_path)) seen[i] = 1;
        if (!seen[i]) {
            nplg_slot_unload(m, &m->slots[i], avoid);
            changed = 1;
        } else {
            if (dst != i) m->slots[dst] = m->slots[i];
            dst++;
        }
    }
    m->count = dst;
    for (i32 i = 0; i < m->count; ++i) changed |= nplg_sync_slot_file(app, m, &m->slots[i], force, avoid);
    scratch_end(sc);
    return changed;
}

/* ---- Public Lifecycle & Management API ---- */

void note_plugins_init(NoteApp *app) {
    NotePluginMgr *m = nplg_ensure_mgr(app);
    if (!m) return;
    m->initialized = 1;
    if (!app->no_config) (void)nplg_rescan(app, m, 1, 0);
}
void note_plugins_free(NoteApp *app) {
    if (!app || !app->plugin_mgr) return;
    NotePluginMgr *m = (NotePluginMgr *)app->plugin_mgr;
    if (m->guest_running) {
        ArenaTemp sc = scratch_begin(0, 0);
        (void)nplg_guest_rpc(m, NDG_REQ_QUIT, STR_EMPTY, STR_EMPTY, STR_EMPTY, NPLG_PING_TIMEOUT_MS, sc.arena, sc.arena, 0, 0, 0, 0);
        scratch_end(sc);
    }
    nplg_guest_kill_all(m);
    for (i32 i = 0; i < m->count; ++i) nplg_wasm_unload(&m->slots[i]);
    os_mem_free(m);
    app->plugin_mgr = 0;
}
b32 note_plugins_poll_reload(NoteApp *app, f64 now_sec) {
    NotePluginMgr *m = (app && !app->no_config) ? nplg_ensure_mgr(app) : 0;
    if (!m || (now_sec > 0.0 && m->next_poll_sec > 0.0 && now_sec < m->next_poll_sec)) return 0;
    m->next_poll_sec = (now_sec > 0.0 ? now_sec : os_now_sec()) + NPLG_POLL_INTERVAL_SEC;
    return nplg_rescan(app, m, 0, 0);
}
static NotePluginSlot *nplg_find_or_scan(NoteApp *app, NotePluginMgr *m, Str name, Arena *avoid) {
    NotePluginSlot *p = nplg_find_slot(m, name);
    if (!p) (void)nplg_rescan(app, m, 0, avoid);
    return p ? p : nplg_find_slot(m, name);
}
b32 note_plugins_reload_one(NoteApp *app, Str plugin_name) {
    NotePluginMgr *m = nplg_ensure_mgr(app);
    NotePluginSlot *p = nplg_find_or_scan(app, m, plugin_name, 0);
    if (!p) return 0;
    nplg_slot_unload(m, p, 0);
    p->consec_traps = 0;
    if (p->enabled) p->state = NPLG_STATE_OK;
    return nplg_sync_slot_file(app, m, p, 1, 0);
}
b32 note_plugins_set_enabled(NoteApp *app, Str plugin_name, b32 enabled) {
    NotePluginMgr *m = nplg_ensure_mgr(app);
    NotePluginSlot *p = nplg_find_slot(m, plugin_name);
    if (!p) return 0;
    p->enabled = enabled ? 1 : 0;
    if (!p->enabled) {
        nplg_slot_unload(m, p, 0);
        if (p->state != NPLG_STATE_QUARANTINED) p->state = NPLG_STATE_DISABLED;
    } else if (p->state == NPLG_STATE_DISABLED) {
        p->state = NPLG_STATE_OK;
        (void)nplg_sync_slot_file(app, m, p, 1, 0);
    }
    return 1;
}
b32 note_plugins_unquarantine(NoteApp *app, Str plugin_name) {
    NotePluginMgr *m = nplg_ensure_mgr(app);
    NotePluginSlot *p = nplg_find_slot(m, plugin_name);
    if (!p) return 0;
    p->consec_traps = 0;
    p->state = p->enabled ? NPLG_STATE_OK : NPLG_STATE_DISABLED;
    if (p->enabled) (void)nplg_sync_slot_file(app, m, p, 1, 0);
    return 1;
}
static b32 note_plugins_load_native(NoteApp *app, Str plugin_name, const char *path,
                                    char *err, isize err_cap) {
    NotePluginMgr *m = nplg_ensure_mgr(app);
    if (!m || plugin_name.len <= 0) return 0;
    const char *use_path = path;
    if ((!use_path || !use_path[0]) && str_eq_nocase(plugin_name, STR("sqlite"))) use_path = "builtin:sqlite";
    if (!use_path || !use_path[0]) return 0;
    NotePluginSlot *p = nplg_upsert_slot(m, plugin_name, use_path, NPLG_RT_NATIVE,
                                         1, NPLG_DEF_FUEL_LIMIT, 1, 0, 0);
    return p ? nplg_guest_load_slot(app, m, p, 0, err, err_cap) : 0;
}
b32 note_plugins_call(NoteApp *app, Str plugin_name, Str op, Str payload,
                      Arena *out_arena, Str *out_reply, char *err, isize err_cap) {
    if (out_reply) *out_reply = STR_EMPTY;
    if (err && err_cap > 0) err[0] = 0;
    NotePluginMgr *m = nplg_ensure_mgr(app);
    if (!m || plugin_name.len <= 0) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "invalid plugin name");
        return 0;
    }
    NotePluginSlot *p = nplg_find_or_scan(app, m, plugin_name, out_arena);
    if (!p && str_eq_nocase(plugin_name, STR("sqlite"))) {
        p = nplg_upsert_slot(m, STR("sqlite"), "builtin:sqlite", NPLG_RT_NATIVE,
                             1, NPLG_DEF_FUEL_LIMIT, 1, 0, out_arena);
    }
    if (!p || !p->enabled || p->state == NPLG_STATE_QUARANTINED) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, !p ? "plugin not found" : (!p->enabled ? "plugin is disabled" : "plugin is quarantined"));
        return 0;
    }
    return (p->runtime == NPLG_RT_WASM) ? nplg_wasm_call(app, p, op, payload, out_arena, out_reply, err, err_cap)
                                        : nplg_guest_call(app, m, p, op, payload, out_arena, out_reply, err, err_cap);
}

/* ---- Menu Operation Executor (REPLACE:, INSERT:, OVERLAY:, or Status) ---- */

static void nplg_mark_tab_edited(NoteApp *app, NoteTab *tab, f64 now_sec) {
    if (tab->is_scratch && tab->scratch_dirty_since <= 0.0) tab->scratch_dirty_since = now_sec;
    note_app_refresh_tab_meta(app, tab);
    note_app_sync_window_title(app);
    app->fast_paint.valid = 0;
}
static i32 nplg_apply_overlay_reply(NoteApp *app, NoteTab *tab, Str author, Str body) {
    if (!app || !tab || !app->overlays) return 0;
    i64 total_ln = doc_total_lines(&tab->doc);
    i32 base_idx = app->overlay_count, added = 0;
    for (Str rem = body; rem.len > 0 && app->overlay_count < NOTE_MAX_OVERLAYS;) {
        Cut lc = str_cut(rem, '\n');
        Str ln = str_trim(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        Cut c1 = str_cut(ln, '|'), c2 = c1.ok ? str_cut(c1.tail, '|') : (Cut){0};
        i64 line_1b = 1, col_0b = 0;
        if (!c2.ok || !str_parse_i64(str_trim(c1.head), &line_1b)) continue;
        (void)str_parse_i64(str_trim(c2.head), &col_0b);
        NoteOverlay *o = &app->overlays[app->overlay_count++];
        *o = (NoteOverlay){ .tab = tab_h_from_idx0(app->active_tab), .line = i64_clamp(0, line_1b - 1, i64_max(0, total_ln - 1)),
                            .col_start = i32_max(0, (i32)col_0b), .col_end = i32_max(0, (i32)col_0b) + 1, .kind = OVL_INFO };
        cstr_copy(o->label, NOTE_OVL_LABEL_CAP, str_trim(c2.tail));
        cstr_copy(o->author, NOTE_OVL_AUTHOR_CAP, author);
        note_overlays_sync_offsets(app, o);
        added++;
    }
    if (added > 0 && overlay_h_is_nil(app->overlay_cur)) (void)note_overlays_goto(app, base_idx);
    app->fast_paint.valid = 0;
    return added;
}
b32 note_plugins_exec_menu_op(NoteApp *app, Str plugin_op, f64 now_sec) {
    if (!app || plugin_op.len <= 0) return 0;
    Str spec = str_trim(plugin_op);
    if (str_starts_with_nocase(spec, STR("plugin:"))) spec = str_trim(str_slice(spec, NPLG_PLUG_PFX_LEN, spec.len));
    Cut sp = str_cut(spec, ':');
    if (!sp.ok) sp = str_cut(spec, '/');
    if (!sp.ok) sp = str_cut(spec, ' ');
    Str pname = sp.ok ? str_trim(sp.head) : spec, op = (sp.ok && str_trim(sp.tail).len > 0) ? str_trim(sp.tail) : STR("run");
    if (pname.len <= 0) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    NoteTab *tab = note_app_active_tab(app);
    Str payload = STR_EMPTY, reply = STR_EMPTY;
    b32 had_sel = 0;
    if (tab && !tab->is_diff) {
        i64 lo = 0, hi = tab->doc.total_bytes;
        had_sel = doc_sel_range(&tab->doc, &lo, &hi);
        i64 want = i64_clamp(0, hi - lo, NPLG_MAX_DOC_PAYLOAD);
        if (want > 0) {
            u8 *pbuf = arena_push_raw(sc.arena, u8, (isize)want + 1);
            i64 got = doc_read_bytes(&tab->doc, lo, pbuf, want);
            pbuf[got] = 0;
            payload = str_make(pbuf, (isize)got);
        }
    }
    char *err = arena_push(sc.arena, char, ERR_CAP);
    if (!note_plugins_call(app, pname, op, payload, sc.arena, &reply, err, ERR_CAP)) {
        note_app_set_status_fmt(app, "Plugin %.*s failed: %s", (i32)pname.len, pname.cdata, err[0] ? err : "error");
        scratch_end(sc);
        return 0;
    }
    if (tab && !tab->is_diff && (str_starts_with(reply, STR("REPLACE:")) || str_starts_with(reply, STR("INSERT:")))) {
        b32 is_rep = str_starts_with(reply, STR("REPLACE:"));
        if (is_rep && !had_sel) doc_select_all(&tab->doc);
        (void)doc_insert_text(&tab->doc, str_slice(reply, is_rep ? NPLG_REPL_PFX_LEN : NPLG_INS_PFX_LEN, reply.len), now_sec, 0);
        nplg_mark_tab_edited(app, tab, now_sec);
    } else if (tab && !tab->is_diff && str_starts_with(reply, STR("OVERLAY:"))) {
        i32 n = nplg_apply_overlay_reply(app, tab, pname, str_slice(reply, NPLG_OVL_PFX_LEN, reply.len));
        note_app_set_status_fmt(app, "Plugin %.*s added %d overlays", (i32)pname.len, pname.cdata, n);
    } else if (reply.len > 0) {
        char *msg = arena_push(sc.arena, char, NPLG_STATUS_TRIM_MAX);
        nplg_copy_clean(msg, NPLG_STATUS_TRIM_MAX, reply);
        note_app_set_status(app, msg);
    } else note_app_set_status_fmt(app, "Plugin %.*s completed", (i32)pname.len, pname.cdata);
    scratch_end(sc);
    return 1;
}

/* ---- Draw & Widget Command Stream Renderer (ND_DRAW_*) ---- */

static Color nplg_unpack_rgba(u32 v) {
    return rgba((u8)((v >> NPLG_SHIFT_R) & BYTE_MASK), (u8)((v >> NPLG_SHIFT_G) & BYTE_MASK),
                (u8)((v >> NPLG_SHIFT_B) & BYTE_MASK), (u8)(v & BYTE_MASK));
}
static b32 nplg_stream_u32(Str s, isize *io_pos, u32 *out) {
    if (*io_pos < 0 || *io_pos + NPLG_DRAW_U32_BYTES > s.len) return 0;
    *out = nd_draw_get_u32_at(s.data + *io_pos);
    *io_pos += NPLG_DRAW_U32_BYTES;
    return 1;
}
static b32 nplg_stream_i32(Str s, isize *io_pos, i32 *out) {
    u32 u = 0u;
    b32 ok = nplg_stream_u32(s, io_pos, &u);
    if (ok) *out = (i32)u;
    return ok;
}
static b32 nplg_stream_rect(Str s, isize *io_pos, Rect pane_r, Rect *out_r) {
    i32 v[NPLG_DRAW_U32_BYTES];
    for (i32 i = 0; i < NPLG_DRAW_U32_BYTES; ++i)
        if (!nplg_stream_i32(s, io_pos, &v[i])) return 0;
    *out_r = rect_make(pane_r.x + v[0], pane_r.y + v[1], v[2], v[NPLG_DRAW_U32_BYTES - 1]);
    return 1;
}
static b32 nplg_stream_slice(Str pay, isize *io_pos, u32 len, Str *out) {
    if ((isize)len > pay.len - *io_pos) return 0;
    *out = str_slice(pay, *io_pos, *io_pos + (isize)len);
    *io_pos += (isize)len;
    return 1;
}
static b32 note_plugins_render_draw_stream(NoteUi *ui, Rect pane_r, Str stream, u32 *out_clicked_btn) {
    if (out_clicked_btn) *out_clicked_btn = 0u;
    if (!ui || !ui->f.c || pane_r.w <= 0 || pane_r.h <= 0 || !stream.data || stream.len < NPLG_DRAW_HDR_BYTES) return 0;
    isize pos = 0;
    u32 magic = 0u, ver = 0u, cmd_cnt = 0u, byte_len = 0u;
    if (!nplg_stream_u32(stream, &pos, &magic) || magic != (u32)ND_DRAW_MAGIC ||
        !nplg_stream_u32(stream, &pos, &ver) || ver != (u32)ND_PLUGIN_API_VERSION ||
        !nplg_stream_u32(stream, &pos, &cmd_cnt) || !nplg_stream_u32(stream, &pos, &byte_len) ||
        (isize)byte_len > stream.len - pos) return 0;
    Str pay = str_slice(stream, pos, pos + (isize)byte_len);
    pos = 0;
    SwCanvas *c = ui->f.c;
    canvas_push_clip(c, pane_r);
    i32 clip_depth = 0;
    u32 max_ops = (cmd_cnt < (u32)NPLG_DRAW_MAX_OPS) ? cmd_cnt : (u32)NPLG_DRAW_MAX_OPS;
    for (u32 ops = 0u; ops < max_ops && pos + NPLG_DRAW_U32_BYTES <= pay.len; ++ops) {
        u32 kind = 0u, col = 0u, flags = 0u, len = 0u, bid = 0u;
        i32 x = 0, y = 0, fpx = NPLG_DRAW_DEF_FPX, thick = 1;
        Rect r = {0};
        Str txt = STR_EMPTY;
        if (!nplg_stream_u32(pay, &pos, &kind)) break;
        if (kind == (u32)ND_DRAW_RECT && nplg_stream_rect(pay, &pos, pane_r, &r) && nplg_stream_u32(pay, &pos, &col)) {
            draw_rect_fill(c, r, nplg_unpack_rgba(col));
        } else if (kind == (u32)ND_DRAW_OUTLINE && nplg_stream_rect(pay, &pos, pane_r, &r) &&
                   nplg_stream_i32(pay, &pos, &thick) && nplg_stream_u32(pay, &pos, &col)) {
            draw_rect_outline(c, r, nplg_unpack_rgba(col), i32_clamp(1, thick, NPLG_DRAW_MAX_THICK));
        } else if (kind == (u32)ND_DRAW_TEXT && nplg_stream_i32(pay, &pos, &x) && nplg_stream_i32(pay, &pos, &y) &&
                   nplg_stream_i32(pay, &pos, &fpx) && nplg_stream_u32(pay, &pos, &col) &&
                   nplg_stream_u32(pay, &pos, &flags) && nplg_stream_u32(pay, &pos, &len) &&
                   nplg_stream_slice(pay, &pos, len, &txt)) {
            OS_FontStyle fst = (flags & (u32)ND_TEXT_MONO) ? OS_FONT_MONO : ((flags & (u32)ND_TEXT_BOLD) ? OS_FONT_BOLD : OS_FONT_REGULAR);
            draw_text(c, fst, i32_clamp(UI_FONT_PX_MIN, fpx, UI_FONT_PX_MAX), pane_r.x + x, pane_r.y + y, txt, nplg_unpack_rgba(col));
        } else if (kind == (u32)ND_DRAW_BUTTON && nplg_stream_rect(pay, &pos, pane_r, &r) &&
                   nplg_stream_u32(pay, &pos, &bid) && nplg_stream_u32(pay, &pos, &len) &&
                   nplg_stream_slice(pay, &pos, len, &txt)) {
            if (ui_button(&ui->f, r, txt, ui_font_px(ui->f.scale, (f32)NPLG_DRAW_DEF_FPX), 1, 0, 0, 0).clicked && out_clicked_btn) *out_clicked_btn = bid;
        } else if (kind == (u32)ND_DRAW_CLIP_PUSH && nplg_stream_rect(pay, &pos, pane_r, &r)) {
            if (clip_depth < NPLG_DRAW_MAX_CLIPS) canvas_push_clip(c, rect_intersect(pane_r, r));
            if (clip_depth < NPLG_DRAW_MAX_CLIPS) clip_depth++;
        } else if (kind == (u32)ND_DRAW_CLIP_POP && clip_depth > 0) {
            canvas_pop_clip(c);
            clip_depth--;
        } else if (kind != (u32)ND_DRAW_CLIP_POP) break;
    }
    while (clip_depth-- > 0) canvas_pop_clip(c);
    canvas_pop_clip(c);
    return 1;
}
