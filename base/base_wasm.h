#pragma once

/*
 * base_wasm.h — Freestanding Pure-C11 Fuel-Metered WebAssembly 1.0 MVP VM.
 *
 * Zero libc/POSIX headers, zero math.h, zero app-domain references.
 * Win64 -nostdlib -Wstack-usage=4096 safe (stacks, module state, and linear memory
 * live on the heap via os_mem_alloc / os_mem_calloc / os_mem_realloc / os_mem_free).
 * Includes base/base_wasm_exec.h at the bottom for the fuel-metered interpreter.
 */

#include "base_str.h"

/* ---- Public Error Codes, Value Types & VM Contract ---- */

typedef u32 WasmErr;
enum {
    WASM_OK = 0, WASM_ERR_BAD_MAGIC = 1, WASM_ERR_BAD_BINARY = 2, WASM_ERR_UNSUPPORTED = 3,
    WASM_ERR_OOM = 4, WASM_ERR_OUT_OF_FUEL = 5, WASM_ERR_TRAP = 6, WASM_ERR_OOB_MEMORY = 7,
    WASM_ERR_DIV_ZERO = 8, WASM_ERR_INT_OVERFLOW = 9, WASM_ERR_STACK_OVERFLOW = 10,
    WASM_ERR_CALL_DEPTH = 11, WASM_ERR_BAD_EXPORT = 12, WASM_ERR_BAD_ARGS = 13,
    WASM_ERR_MISSING_IMPORT = 14, WASM_ERR_HOST_TRAP = 15,
};

typedef u8 WasmValType;
enum {
    WASM_VAL_I32 = 0x7Fu, WASM_VAL_I64 = 0x7Eu, WASM_VAL_F32 = 0x7Du, WASM_VAL_F64 = 0x7Cu,
    WASM_ERR_MSG_CAP = 192,
};

typedef union {
    i32 i;
    u32 u;
    i64 l;
    u64 ul;
    f32 f;
    f64 d;
} WasmVal;

typedef struct WasmVm WasmVm;
typedef WasmErr (*WasmHostFn)(WasmVm *vm, void *user_ctx,
                              const WasmVal *args, i32 argc,
                              WasmVal *rets, i32 retc);

struct WasmVm {
    u8        *mem;
    usize      mem_size;
    u32        mem_pages;
    u32        mem_max_pages; /* hard-capped <= 256 pages (16 MiB) */
    u64        fuel;
    u64        fuel_used;
    WasmErr    last_err;
    i32        trap_func;
    u32        trap_pc;
    char       err_msg[WASM_ERR_MSG_CAP];
    void      *internal; /* opaque heap state holding parsed module, stacks, globals, imports */
};

static inline const char *wasm_err_str(WasmErr e) {
    static const char *const kStr[] = {
        "ok", "bad wasm magic or version", "malformed wasm binary", "unsupported wasm feature",
        "out of memory", "out of fuel", "wasm trap", "out-of-bounds memory access",
        "integer divide by zero", "integer overflow", "value stack overflow",
        "call stack depth exceeded", "export not found or invalid", "invalid call arguments",
        "unbound host import", "host function trap",
    };
    return (e < (u32)countof(kStr)) ? kStr[e] : "unknown wasm error";
}

/* ---- VM Limits, Binary Format Constants & MVP Opcodes ---- */

enum {
    WASM_PAGE_SIZE      = 65536u, WASM_HARD_MAX_PAGES = 256u, WASM_HEADER_LEN     = 8,
    WASM_MAGIC_0        = 0x00u,  WASM_MAGIC_1        = 0x61u, WASM_MAGIC_2       = 0x73u,
    WASM_MAGIC_3        = 0x6Du,  WASM_VER_0          = 0x01u, WASM_VER_1         = 0x00u,
    WASM_VER_2          = 0x00u,  WASM_VER_3          = 0x00u, WASM_VAL_STACK_CAP = 8192u,
    WASM_CTRL_STACK_CAP = 2048u,  WASM_CALL_STACK_CAP = 256u,  WASM_MAX_MODULE_LEN = 32 * 1024 * 1024,
    WASM_MAX_TYPES      = 4096u,  WASM_MAX_FUNCS      = 8192u, WASM_MAX_GLOBALS   = 4096u,
    WASM_MAX_EXPORTS    = 4096u,  WASM_MAX_TABLE      = 8192u, WASM_MAX_LOCALS    = 4096u,
    WASM_MAX_PARAMS     = 256u,   WASM_MAX_RETS       = 64u,   WASM_MAX_BR_TARGETS = 4096u,
    WASM_START_FUEL     = 1000000u, WASM_GROW_INIT_CAP = 16u,  WASM_GROW_MUL      = 2u,
};

enum {
    WASM_LEB_CONT      = 0x80u, WASM_LEB_DATA       = 0x7Fu, WASM_LEB_SIGN       = 0x40u,
    WASM_LEB_STEP      = 7u,    WASM_LEB32_LAST_SH  = 28u,   WASM_LEB32_U_BAD    = 0xF0u,
    WASM_LEB32_S_MASK  = 0x78u, WASM_LEB32_S_NEG    = 0x78u, WASM_LEB64_LAST_SH  = 63u,
    WASM_LEB64_S_NEG   = 0x7Fu, WASM_TAG_FUNC_TYPE  = 0x60u, WASM_TAG_FUNCREF    = 0x70u,
    WASM_BLOCK_VOID    = 0x40u, WASM_LIMIT_MIN_ONLY = 0x00u, WASM_LIMIT_MIN_MAX  = 0x01u,
};

enum {
    WASM_SEC_CUSTOM = 0u, WASM_SEC_TYPE   = 1u, WASM_SEC_IMPORT = 2u, WASM_SEC_FUNCTION = 3u,
    WASM_SEC_TABLE  = 4u, WASM_SEC_MEMORY = 5u, WASM_SEC_GLOBAL = 6u, WASM_SEC_EXPORT   = 7u,
    WASM_SEC_START  = 8u, WASM_SEC_ELEMENT = 9u, WASM_SEC_CODE  = 10u, WASM_SEC_DATA    = 11u,
    WASM_KIND_FUNC  = 0u, WASM_KIND_TABLE = 1u, WASM_KIND_MEM   = 2u, WASM_KIND_GLOBAL  = 3u,
    WASM_CTRL_FUNC  = 0u, WASM_CTRL_BLOCK = 1u, WASM_CTRL_LOOP  = 2u, WASM_CTRL_IF      = 3u,
};

enum {
    WASM_OP_UNREACHABLE = 0x00u, WASM_OP_NOP = 0x01u, WASM_OP_BLOCK = 0x02u, WASM_OP_LOOP = 0x03u,
    WASM_OP_IF = 0x04u, WASM_OP_ELSE = 0x05u, WASM_OP_END = 0x0Bu, WASM_OP_BR = 0x0Cu,
    WASM_OP_BR_IF = 0x0Du, WASM_OP_BR_TABLE = 0x0Eu, WASM_OP_RETURN = 0x0Fu, WASM_OP_CALL = 0x10u,
    WASM_OP_CALL_INDIRECT = 0x11u, WASM_OP_DROP = 0x1Au, WASM_OP_SELECT = 0x1Bu,
    WASM_OP_LOCAL_GET = 0x20u, WASM_OP_LOCAL_SET = 0x21u, WASM_OP_LOCAL_TEE = 0x22u,
    WASM_OP_GLOBAL_GET = 0x23u, WASM_OP_GLOBAL_SET = 0x24u,
    WASM_OP_I32_LOAD = 0x28u, WASM_OP_I64_LOAD = 0x29u, WASM_OP_F32_LOAD = 0x2Au, WASM_OP_F64_LOAD = 0x2Bu,
    WASM_OP_I32_LOAD8_S = 0x2Cu, WASM_OP_I32_LOAD8_U = 0x2Du, WASM_OP_I32_LOAD16_S = 0x2Eu, WASM_OP_I32_LOAD16_U = 0x2Fu,
    WASM_OP_I64_LOAD8_S = 0x30u, WASM_OP_I64_LOAD8_U = 0x31u, WASM_OP_I64_LOAD16_S = 0x32u, WASM_OP_I64_LOAD16_U = 0x33u,
    WASM_OP_I64_LOAD32_S = 0x34u, WASM_OP_I64_LOAD32_U = 0x35u, WASM_OP_I32_STORE = 0x36u, WASM_OP_I64_STORE = 0x37u,
    WASM_OP_F32_STORE = 0x38u, WASM_OP_F64_STORE = 0x39u, WASM_OP_I32_STORE8 = 0x3Au, WASM_OP_I32_STORE16 = 0x3Bu,
    WASM_OP_I64_STORE8 = 0x3Cu, WASM_OP_I64_STORE16 = 0x3Du, WASM_OP_I64_STORE32 = 0x3Eu, WASM_OP_MEM_SIZE = 0x3Fu,
    WASM_OP_MEM_GROW = 0x40u, WASM_OP_I32_CONST = 0x41u, WASM_OP_I64_CONST = 0x42u, WASM_OP_F32_CONST = 0x43u,
    WASM_OP_F64_CONST = 0x44u, WASM_OP_I32_EQZ = 0x45u, WASM_OP_I32_EQ = 0x46u, WASM_OP_I32_NE = 0x47u,
    WASM_OP_I32_LT_S = 0x48u, WASM_OP_I32_LT_U = 0x49u, WASM_OP_I32_GT_S = 0x4Au, WASM_OP_I32_GT_U = 0x4Bu,
    WASM_OP_I32_LE_S = 0x4Cu, WASM_OP_I32_LE_U = 0x4Du, WASM_OP_I32_GE_S = 0x4Eu, WASM_OP_I32_GE_U = 0x4Fu,
    WASM_OP_I64_EQZ = 0x50u, WASM_OP_I64_EQ = 0x51u, WASM_OP_I64_NE = 0x52u, WASM_OP_I64_LT_S = 0x53u,
    WASM_OP_I64_LT_U = 0x54u, WASM_OP_I64_GT_S = 0x55u, WASM_OP_I64_GT_U = 0x56u, WASM_OP_I64_LE_S = 0x57u,
    WASM_OP_I64_LE_U = 0x58u, WASM_OP_I64_GE_S = 0x59u, WASM_OP_I64_GE_U = 0x5Au, WASM_OP_F32_EQ = 0x5Bu,
    WASM_OP_F32_NE = 0x5Cu, WASM_OP_F32_LT = 0x5Du, WASM_OP_F32_GT = 0x5Eu, WASM_OP_F32_LE = 0x5Fu,
    WASM_OP_F32_GE = 0x60u, WASM_OP_F64_EQ = 0x61u, WASM_OP_F64_NE = 0x62u, WASM_OP_F64_LT = 0x63u,
    WASM_OP_F64_GT = 0x64u, WASM_OP_F64_LE = 0x65u, WASM_OP_F64_GE = 0x66u, WASM_OP_I32_CLZ = 0x67u,
    WASM_OP_I32_CTZ = 0x68u, WASM_OP_I32_POPCNT = 0x69u, WASM_OP_I32_ADD = 0x6Au, WASM_OP_I32_SUB = 0x6Bu,
    WASM_OP_I32_MUL = 0x6Cu, WASM_OP_I32_DIV_S = 0x6Du, WASM_OP_I32_DIV_U = 0x6Eu, WASM_OP_I32_REM_S = 0x6Fu,
    WASM_OP_I32_REM_U = 0x70u, WASM_OP_I32_AND = 0x71u, WASM_OP_I32_OR = 0x72u, WASM_OP_I32_XOR = 0x73u,
    WASM_OP_I32_SHL = 0x74u, WASM_OP_I32_SHR_S = 0x75u, WASM_OP_I32_SHR_U = 0x76u, WASM_OP_I32_ROTL = 0x77u,
    WASM_OP_I32_ROTR = 0x78u, WASM_OP_I64_CLZ = 0x79u, WASM_OP_I64_CTZ = 0x7Au, WASM_OP_I64_POPCNT = 0x7Bu,
    WASM_OP_I64_ADD = 0x7Cu, WASM_OP_I64_SUB = 0x7Du, WASM_OP_I64_MUL = 0x7Eu, WASM_OP_I64_DIV_S = 0x7Fu,
    WASM_OP_I64_DIV_U = 0x80u, WASM_OP_I64_REM_S = 0x81u, WASM_OP_I64_REM_U = 0x82u, WASM_OP_I64_AND = 0x83u,
    WASM_OP_I64_OR = 0x84u, WASM_OP_I64_XOR = 0x85u, WASM_OP_I64_SHL = 0x86u, WASM_OP_I64_SHR_S = 0x87u,
    WASM_OP_I64_SHR_U = 0x88u, WASM_OP_I64_ROTL = 0x89u, WASM_OP_I64_ROTR = 0x8Au, WASM_OP_F32_ABS = 0x8Bu,
    WASM_OP_F32_NEG = 0x8Cu, WASM_OP_F32_CEIL = 0x8Du, WASM_OP_F32_FLOOR = 0x8Eu, WASM_OP_F32_TRUNC = 0x8Fu,
    WASM_OP_F32_NEAREST = 0x90u, WASM_OP_F32_SQRT = 0x91u, WASM_OP_F32_ADD = 0x92u, WASM_OP_F32_SUB = 0x93u,
    WASM_OP_F32_MUL = 0x94u, WASM_OP_F32_DIV = 0x95u, WASM_OP_F32_MIN = 0x96u, WASM_OP_F32_MAX = 0x97u,
    WASM_OP_F32_COPYSIGN = 0x98u, WASM_OP_F64_ABS = 0x99u, WASM_OP_F64_NEG = 0x9Au, WASM_OP_F64_CEIL = 0x9Bu,
    WASM_OP_F64_FLOOR = 0x9Cu, WASM_OP_F64_TRUNC = 0x9Du, WASM_OP_F64_NEAREST = 0x9Eu, WASM_OP_F64_SQRT = 0x9Fu,
    WASM_OP_F64_ADD = 0xA0u, WASM_OP_F64_SUB = 0xA1u, WASM_OP_F64_MUL = 0xA2u, WASM_OP_F64_DIV = 0xA3u,
    WASM_OP_F64_MIN = 0xA4u, WASM_OP_F64_MAX = 0xA5u, WASM_OP_F64_COPYSIGN = 0xA6u, WASM_OP_I32_WRAP_I64 = 0xA7u,
    WASM_OP_I32_TRUNC_F32_S = 0xA8u, WASM_OP_I32_TRUNC_F32_U = 0xA9u, WASM_OP_I32_TRUNC_F64_S = 0xAAu,
    WASM_OP_I32_TRUNC_F64_U = 0xABu, WASM_OP_I64_EXTEND_I32_S = 0xACu, WASM_OP_I64_EXTEND_I32_U = 0xADu,
    WASM_OP_I64_TRUNC_F32_S = 0xAEu, WASM_OP_I64_TRUNC_F32_U = 0xAFu, WASM_OP_I64_TRUNC_F64_S = 0xB0u,
    WASM_OP_I64_TRUNC_F64_U = 0xB1u, WASM_OP_F32_CVT_I32_S = 0xB2u, WASM_OP_F32_CVT_I32_U = 0xB3u,
    WASM_OP_F32_CVT_I64_S = 0xB4u, WASM_OP_F32_CVT_I64_U = 0xB5u, WASM_OP_F32_DEMOTE_F64 = 0xB6u,
    WASM_OP_F64_CVT_I32_S = 0xB7u, WASM_OP_F64_CVT_I32_U = 0xB8u, WASM_OP_F64_CVT_I64_S = 0xB9u,
    WASM_OP_F64_CVT_I64_U = 0xBAu, WASM_OP_F64_PROMOTE_F32 = 0xBBu, WASM_OP_I32_REINT_F32 = 0xBCu,
    WASM_OP_I64_REINT_F64 = 0xBDu, WASM_OP_F32_REINT_I32 = 0xBEu, WASM_OP_F64_REINT_I64 = 0xBFu,
    WASM_OP_I32_EXT8_S = 0xC0u, WASM_OP_I32_EXT16_S = 0xC1u, WASM_OP_I64_EXT8_S = 0xC2u,
    WASM_OP_I64_EXT16_S = 0xC3u, WASM_OP_I64_EXT32_S = 0xC4u,
};

/* ---- Internal Module & Execution State (Heap Allocated) ---- */

typedef struct {
    const u8 *data;
    u32       pos, end;
} WasmReader;

typedef struct {
    u32 param_off, param_cnt;
    u32 ret_off, ret_cnt;
} WasmFuncType;

typedef struct {
    u32        type_idx, local_cnt;
    b32        is_import;
    Str        mod_name, fn_name;
    WasmHostFn host_fn;
    void      *host_ctx;
    u32        code_off, code_len;
    u32        ctrl_off, ctrl_cnt;
} WasmFunc;

typedef struct {
    WasmValType type;
    b32         is_mut;
    WasmVal     val;
} WasmGlobal;

typedef struct {
    Str name;
    u8  kind;
    u32 idx;
} WasmExport;

typedef struct {
    u32 start_pc, else_pc, end_pc;
    u8  kind, arity;
} WasmCtrlEntry;

typedef struct {
    u32 cont_pc, end_pc, val_sp;
    u8  kind, arity;
} WasmCtrlFrame;

typedef struct {
    i32 func_idx;
    u32 ret_pc, local_base, val_base, ctrl_base, ret_cnt;
} WasmCallFrame;

typedef struct {
    u8            *mod_bytes;
    u32            mod_len;
    WasmFuncType  *types;
    u32            type_count;
    WasmValType   *type_pool;
    u32            type_pool_len, type_pool_cap;
    WasmFunc      *funcs;
    u32            func_count, func_cap, import_func_count, defined_func_count;
    WasmGlobal    *globals;
    u32            global_count, global_cap;
    WasmExport    *exports;
    u32            export_count;
    i32           *table;
    u32            table_size, table_max;
    b32            has_table, has_mem, has_code, start_ran;
    i32            start_func;
    WasmCtrlEntry *ctrls;
    u32            ctrl_len, ctrl_cap;
    WasmVal       *val_stack, *host_args, *host_rets;
    WasmCtrlFrame *ctrl_stack;
    WasmCallFrame *call_stack;
    u32            val_sp, ctrl_sp, call_sp;
} WasmState;

static inline WasmErr wasm_vm_call(WasmVm *vm, i32 func_idx, u64 fuel_budget,
                                   const WasmVal *args, i32 argc,
                                   WasmVal *rets, i32 retc);

/* ---- Error / Trap Helpers ---- */

static inline WasmErr wasm_trap(WasmVm *vm, WasmErr err, i32 func_idx, u32 pc, const char *msg) {
    if (vm) {
        vm->last_err  = err;
        vm->trap_func = func_idx;
        vm->trap_pc   = pc;
        cstr_copy_cstr(vm->err_msg, WASM_ERR_MSG_CAP, msg ? msg : wasm_err_str(err));
    }
    return err;
}

static inline WasmErr wasm_fail(WasmVm *vm, WasmErr err, const char *msg) {
    return wasm_trap(vm, err, IDX_NONE, 0u, msg);
}

/* ---- Binary Reader & Strict LEB128 Decoders ---- */

static inline b32 wasm_read_byte(WasmReader *r, u8 *out) {
    if (r->pos >= r->end) return 0;
    *out = r->data[r->pos++];
    return 1;
}

static inline b32 wasm_read_bytes(WasmReader *r, u32 n, const u8 **out) {
    if (n > r->end - r->pos) return 0;
    if (out) *out = r->data + r->pos;
    r->pos += n;
    return 1;
}

static inline b32 wasm_read_uleb32(WasmReader *r, u32 *out) {
    u32 val = 0u, shift = 0u;
    for (;;) {
        u8 b = 0u;
        if (!wasm_read_byte(r, &b)) return 0;
        if (shift == WASM_LEB32_LAST_SH && (b & WASM_LEB32_U_BAD) != 0u) return 0;
        val |= (u32)(b & WASM_LEB_DATA) << shift;
        if ((b & WASM_LEB_CONT) == 0u) {
            *out = val;
            return 1;
        }
        shift += WASM_LEB_STEP;
    }
}

static inline b32 wasm_read_sleb32(WasmReader *r, i32 *out) {
    u32 val = 0u, shift = 0u;
    for (;;) {
        u8 b = 0u;
        if (!wasm_read_byte(r, &b)) return 0;
        if (shift == WASM_LEB32_LAST_SH) {
            u8 hi = b & WASM_LEB32_S_MASK;
            if ((b & WASM_LEB_CONT) != 0u || (hi != 0u && hi != WASM_LEB32_S_NEG)) return 0;
        }
        val |= (u32)(b & WASM_LEB_DATA) << shift;
        shift += WASM_LEB_STEP;
        if ((b & WASM_LEB_CONT) == 0u) {
            if (shift <= WASM_LEB32_LAST_SH && (b & WASM_LEB_SIGN) != 0u) val |= (~0u << shift);
            *out = (i32)val;
            return 1;
        }
    }
}

static inline b32 wasm_read_sleb64(WasmReader *r, i64 *out) {
    u64 val = 0u;
    u32 shift = 0u;
    for (;;) {
        u8 b = 0u;
        if (!wasm_read_byte(r, &b)) return 0;
        if (shift == WASM_LEB64_LAST_SH && b != 0u && b != WASM_LEB64_S_NEG) return 0;
        val |= (u64)(b & WASM_LEB_DATA) << shift;
        shift += WASM_LEB_STEP;
        if ((b & WASM_LEB_CONT) == 0u) {
            if (shift <= WASM_LEB64_LAST_SH && (b & WASM_LEB_SIGN) != 0u) val |= (~0ull << shift);
            *out = (i64)val;
            return 1;
        }
    }
}

static inline b32 wasm_read_str(WasmReader *r, Str *out) {
    u32 len = 0u;
    const u8 *ptr = 0;
    if (!wasm_read_uleb32(r, &len) || !wasm_read_bytes(r, len, &ptr)) return 0;
    *out = str_make(ptr, (isize)len);
    return 1;
}

static inline b32 wasm_valtype_valid(u8 t) {
    return t == WASM_VAL_I32 || t == WASM_VAL_I64 || t == WASM_VAL_F32 || t == WASM_VAL_F64;
}

static inline b32 wasm_read_limits(WasmReader *r, u32 *out_min, b32 *out_has_max, u32 *out_max) {
    u8 flags = 0u;
    u32 lo = 0u, hi = 0u;
    if (!wasm_read_byte(r, &flags) || (flags != WASM_LIMIT_MIN_ONLY && flags != WASM_LIMIT_MIN_MAX)) return 0;
    if (!wasm_read_uleb32(r, &lo)) return 0;
    if (flags == WASM_LIMIT_MIN_MAX && (!wasm_read_uleb32(r, &hi) || hi < lo)) return 0;
    *out_min     = lo;
    *out_has_max = (flags == WASM_LIMIT_MIN_MAX) ? 1 : 0;
    *out_max     = hi;
    return 1;
}

static inline b32 wasm_grow(void **ptr, u32 *cap, u32 need, u32 max_cap, usize elem_sz) {
    if (need > max_cap) return 0;
    if (need <= *cap) return 1;
    u32 nc = (*cap > 0u) ? *cap : WASM_GROW_INIT_CAP;
    while (nc < need) nc = (nc > max_cap / WASM_GROW_MUL) ? max_cap : (nc * WASM_GROW_MUL);
    void *np = os_mem_realloc(*ptr, (usize)nc * elem_sz);
    if (!np) return 0;
    *ptr = np;
    *cap = nc;
    return 1;
}

/* ---- Constant Init Expression Evaluator ---- */

static inline WasmErr wasm_eval_init_expr(WasmVm *vm, WasmState *st, WasmReader *r,
                                          WasmValType expect, WasmVal *out) {
    u8 op = 0u, end_op = 0u;
    if (!wasm_read_byte(r, &op)) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "truncated init expr");
    WasmVal v;
    v.ul = 0u;
    WasmValType got = WASM_VAL_I32;
    const u8 *p = 0;
    if (op == WASM_OP_I32_CONST) {
        if (!wasm_read_sleb32(r, &v.i)) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad i32 init");
    } else if (op == WASM_OP_I64_CONST) {
        if (!wasm_read_sleb64(r, &v.l)) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad i64 init");
        got = WASM_VAL_I64;
    } else if (op == WASM_OP_F32_CONST) {
        if (!wasm_read_bytes(r, (u32)sizeof(f32), &p)) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad f32 init");
        mem_copy(&v.f, p, sizeof(f32));
        got = WASM_VAL_F32;
    } else if (op == WASM_OP_F64_CONST) {
        if (!wasm_read_bytes(r, (u32)sizeof(f64), &p)) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad f64 init");
        mem_copy(&v.d, p, sizeof(f64));
        got = WASM_VAL_F64;
    } else if (op == WASM_OP_GLOBAL_GET) {
        u32 gidx = 0u;
        if (!wasm_read_uleb32(r, &gidx) || gidx >= st->global_count || st->globals[gidx].is_mut) {
            return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad global.get init");
        }
        v   = st->globals[gidx].val;
        got = st->globals[gidx].type;
    } else {
        return wasm_fail(vm, WASM_ERR_BAD_BINARY, "invalid init expr opcode");
    }
    if (!wasm_read_byte(r, &end_op) || end_op != WASM_OP_END) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "init missing end");
    if (got != expect) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "init expr type mismatch");
    *out = v;
    return WASM_OK;
}

/* ---- Bytecode Structural Validator & Control-Flow Table Builder ---- */

static inline WasmErr wasm_validate_body(WasmVm *vm, WasmState *st, u32 fn_idx) {
    static const u8 kMemMaxAlign[] = {
        2u, 3u, 2u, 3u, 0u, 0u, 1u, 1u, 0u, 0u, 1u, 1u, 2u, 2u,
        2u, 3u, 2u, 3u, 0u, 1u, 0u, 1u, 2u,
    };
    WasmFunc *fn = &st->funcs[fn_idx];
    u32 total_locals = st->types[fn->type_idx].param_cnt + fn->local_cnt;
    WasmReader r = { st->mod_bytes, fn->code_off, fn->code_off + fn->code_len };
    fn->ctrl_off = st->ctrl_len;
    u32 depth = 1u;
    st->ctrl_stack[0].kind   = WASM_CTRL_FUNC;
    st->ctrl_stack[0].end_pc = 0u;
    while (r.pos < r.end) {
        u32 op_pc = r.pos;
        u8 op = 0u;
        if (!wasm_read_byte(&r, &op)) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "truncated code");
        if (op == WASM_OP_BLOCK || op == WASM_OP_LOOP || op == WASM_OP_IF) {
            u8 bt = 0u;
            if (!wasm_read_byte(&r, &bt)) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad blocktype");
            if (bt != WASM_BLOCK_VOID && !wasm_valtype_valid(bt)) return wasm_fail(vm, WASM_ERR_UNSUPPORTED, "bad blocktype");
            if (depth >= WASM_CTRL_STACK_CAP) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "control nesting too deep");
            if (!wasm_grow((void **)&st->ctrls, &st->ctrl_cap, st->ctrl_len + 1u,
                           WASM_MAX_FUNCS * WASM_GROW_INIT_CAP, sizeof(WasmCtrlEntry))) {
                return wasm_fail(vm, WASM_ERR_OOM, "ctrl table oom");
            }
            u32 eidx = st->ctrl_len++;
            WasmCtrlEntry *ce = &st->ctrls[eidx];
            ce->start_pc = op_pc;
            ce->else_pc  = 0u;
            ce->end_pc   = 0u;
            ce->kind     = (op == WASM_OP_BLOCK) ? WASM_CTRL_BLOCK
                         : (op == WASM_OP_LOOP)  ? WASM_CTRL_LOOP : WASM_CTRL_IF;
            ce->arity    = (bt == WASM_BLOCK_VOID) ? 0u : 1u;
            st->ctrl_stack[depth].kind   = ce->kind;
            st->ctrl_stack[depth].end_pc = eidx;
            depth++;
        } else if (op == WASM_OP_ELSE) {
            if (depth <= 1u || st->ctrl_stack[depth - 1u].kind != WASM_CTRL_IF) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad else");
            WasmCtrlEntry *ce = &st->ctrls[st->ctrl_stack[depth - 1u].end_pc];
            if (ce->else_pc != 0u) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "duplicate else");
            ce->else_pc = op_pc;
        } else if (op == WASM_OP_END) {
            depth--;
            if (depth == 0u) {
                if (r.pos != r.end) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "trailing code bytes");
                break;
            }
            WasmCtrlEntry *ce = &st->ctrls[st->ctrl_stack[depth].end_pc];
            if (ce->kind == WASM_CTRL_IF && ce->else_pc == 0u && ce->arity != 0u) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "if no else");
            ce->end_pc = op_pc;
        } else if (op == WASM_OP_BR || op == WASM_OP_BR_IF) {
            u32 lbl = 0u;
            if (!wasm_read_uleb32(&r, &lbl) || lbl >= depth) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad branch label");
        } else if (op == WASM_OP_BR_TABLE) {
            u32 cnt = 0u;
            if (!wasm_read_uleb32(&r, &cnt) || cnt > WASM_MAX_BR_TARGETS) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad br_table");
            for (u32 k = 0u; k <= cnt; ++k) {
                u32 lbl = 0u;
                if (!wasm_read_uleb32(&r, &lbl) || lbl >= depth) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad br_table target");
            }
        } else if (op == WASM_OP_CALL) {
            u32 fidx = 0u;
            if (!wasm_read_uleb32(&r, &fidx) || fidx >= st->func_count) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad call func");
        } else if (op == WASM_OP_CALL_INDIRECT) {
            u32 tidx = 0u;
            u8 resv = 0u;
            if (!wasm_read_uleb32(&r, &tidx) || tidx >= st->type_count || !wasm_read_byte(&r, &resv) || resv != 0u) {
                return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad call_indirect");
            }
        } else if (op == WASM_OP_LOCAL_GET || op == WASM_OP_LOCAL_SET || op == WASM_OP_LOCAL_TEE) {
            u32 lidx = 0u;
            if (!wasm_read_uleb32(&r, &lidx) || lidx >= total_locals) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad local idx");
        } else if (op == WASM_OP_GLOBAL_GET || op == WASM_OP_GLOBAL_SET) {
            u32 gidx = 0u;
            if (!wasm_read_uleb32(&r, &gidx) || gidx >= st->global_count) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad global idx");
            if (op == WASM_OP_GLOBAL_SET && !st->globals[gidx].is_mut) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "immutable global");
        } else if (op >= WASM_OP_I32_LOAD && op <= WASM_OP_I64_STORE32) {
            u32 al = 0u, off = 0u;
            if (!wasm_read_uleb32(&r, &al) || !wasm_read_uleb32(&r, &off) || al > kMemMaxAlign[op - WASM_OP_I32_LOAD]) {
                return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad memarg");
            }
        } else if (op == WASM_OP_MEM_SIZE || op == WASM_OP_MEM_GROW) {
            u8 resv = 0u;
            if (!wasm_read_byte(&r, &resv) || resv != 0u) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad memory reserved byte");
        } else if (op == WASM_OP_I32_CONST) {
            i32 tmp = 0;
            if (!wasm_read_sleb32(&r, &tmp)) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad i32.const");
        } else if (op == WASM_OP_I64_CONST) {
            i64 tmp = 0;
            if (!wasm_read_sleb64(&r, &tmp)) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad i64.const");
        } else if (op == WASM_OP_F32_CONST || op == WASM_OP_F64_CONST) {
            u32 sz = (op == WASM_OP_F32_CONST) ? (u32)sizeof(f32) : (u32)sizeof(f64);
            if (!wasm_read_bytes(&r, sz, 0)) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad float const");
        } else if (op != WASM_OP_UNREACHABLE && op != WASM_OP_NOP && op != WASM_OP_RETURN &&
                   op != WASM_OP_DROP && op != WASM_OP_SELECT &&
                   !(op >= WASM_OP_I32_EQZ && op <= WASM_OP_I64_EXT32_S)) {
            return wasm_fail(vm, WASM_ERR_UNSUPPORTED, "unsupported wasm opcode");
        }
    }
    if (depth != 0u) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "unclosed control block");
    fn->ctrl_cnt = st->ctrl_len - fn->ctrl_off;
    return WASM_OK;
}

/* ---- Module Section Parsers ---- */

static inline WasmErr wasm_alloc_memory(WasmVm *vm, WasmState *st, u32 min_p,
                                        b32 has_max, u32 mod_max, u32 cap_pages) {
    if (st->has_mem) return wasm_fail(vm, WASM_ERR_UNSUPPORTED, "multiple memories unsupported");
    u32 eff = (cap_pages == 0u || cap_pages > WASM_HARD_MAX_PAGES) ? WASM_HARD_MAX_PAGES : cap_pages;
    if (has_max && mod_max < eff) eff = mod_max;
    if (min_p > eff) return wasm_fail(vm, WASM_ERR_OOM, "initial memory exceeds limit");
    usize bytes = (usize)min_p * (usize)WASM_PAGE_SIZE;
    if (bytes > 0u) {
        vm->mem = (u8 *)os_mem_calloc(bytes, 1u);
        if (!vm->mem) return wasm_fail(vm, WASM_ERR_OOM, "linear memory oom");
    }
    vm->mem_size      = bytes;
    vm->mem_pages     = min_p;
    vm->mem_max_pages = eff;
    st->has_mem       = 1;
    return WASM_OK;
}

static inline WasmErr wasm_alloc_table(WasmVm *vm, WasmState *st, u32 min_n, b32 has_max, u32 max_n) {
    if (st->has_table) return wasm_fail(vm, WASM_ERR_UNSUPPORTED, "multiple tables unsupported");
    if (min_n > WASM_MAX_TABLE) return wasm_fail(vm, WASM_ERR_OOM, "table too large");
    if (min_n > 0u) {
        st->table = (i32 *)os_mem_alloc((usize)min_n * sizeof(i32));
        if (!st->table) return wasm_fail(vm, WASM_ERR_OOM, "table oom");
        for (u32 i = 0u; i < min_n; ++i) st->table[i] = IDX_NONE;
    }
    st->table_size = min_n;
    st->table_max  = has_max ? u32_min(max_n, WASM_MAX_TABLE) : WASM_MAX_TABLE;
    st->has_table  = 1;
    return WASM_OK;
}

static inline WasmErr wasm_read_valtypes(WasmVm *vm, WasmState *st, WasmReader *r,
                                         u32 max_n, u32 *out_off, u32 *out_cnt) {
    u32 n = 0u;
    if (!wasm_read_uleb32(r, &n) || n > max_n) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad valtype count");
    *out_off = st->type_pool_len;
    *out_cnt = n;
    if (n == 0u) return WASM_OK;
    if (!wasm_grow((void **)&st->type_pool, &st->type_pool_cap, st->type_pool_len + n,
                   WASM_MAX_TYPES * WASM_MAX_PARAMS, sizeof(WasmValType))) {
        return wasm_fail(vm, WASM_ERR_OOM, "type pool oom");
    }
    for (u32 j = 0u; j < n; ++j) {
        u8 vt = 0u;
        if (!wasm_read_byte(r, &vt) || !wasm_valtype_valid(vt)) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad valtype");
        st->type_pool[st->type_pool_len++] = vt;
    }
    return WASM_OK;
}

static inline WasmErr wasm_parse_sec_type(WasmVm *vm, WasmState *st, WasmReader *r) {
    u32 cnt = 0u;
    if (!wasm_read_uleb32(r, &cnt) || cnt > WASM_MAX_TYPES) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad type count");
    if (cnt > 0u) {
        st->types = (WasmFuncType *)os_mem_calloc(cnt, sizeof(WasmFuncType));
        if (!st->types) return wasm_fail(vm, WASM_ERR_OOM, "type table oom");
    }
    st->type_count = cnt;
    for (u32 i = 0u; i < cnt; ++i) {
        u8 tag = 0u;
        if (!wasm_read_byte(r, &tag) || tag != WASM_TAG_FUNC_TYPE) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad functype");
        WasmErr e1 = wasm_read_valtypes(vm, st, r, WASM_MAX_PARAMS, &st->types[i].param_off, &st->types[i].param_cnt);
        if (e1 != WASM_OK) return e1;
        WasmErr e2 = wasm_read_valtypes(vm, st, r, WASM_MAX_RETS, &st->types[i].ret_off, &st->types[i].ret_cnt);
        if (e2 != WASM_OK) return e2;
    }
    return WASM_OK;
}

static inline WasmErr wasm_parse_table_desc(WasmVm *vm, WasmState *st, WasmReader *r) {
    u8 et = 0u;
    u32 lo = 0u, hi = 0u;
    b32 hm = 0;
    if (!wasm_read_byte(r, &et) || et != WASM_TAG_FUNCREF || !wasm_read_limits(r, &lo, &hm, &hi)) {
        return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad table desc");
    }
    return wasm_alloc_table(vm, st, lo, hm, hi);
}

static inline WasmErr wasm_parse_mem_desc(WasmVm *vm, WasmState *st, WasmReader *r, u32 cap_pages) {
    u32 lo = 0u, hi = 0u;
    b32 hm = 0;
    if (!wasm_read_limits(r, &lo, &hm, &hi)) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad memory desc");
    return wasm_alloc_memory(vm, st, lo, hm, hi, cap_pages);
}

static inline WasmErr wasm_parse_sec_import(WasmVm *vm, WasmState *st, WasmReader *r, u32 cap_pages) {
    u32 cnt = 0u;
    if (!wasm_read_uleb32(r, &cnt) || cnt > WASM_MAX_FUNCS) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad import count");
    for (u32 i = 0u; i < cnt; ++i) {
        Str mod = STR_EMPTY, name = STR_EMPTY;
        u8 kind = 0u;
        if (!wasm_read_str(r, &mod) || !wasm_read_str(r, &name) || !wasm_read_byte(r, &kind)) {
            return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad import header");
        }
        if (kind == WASM_KIND_FUNC) {
            u32 tidx = 0u;
            if (!wasm_read_uleb32(r, &tidx) || tidx >= st->type_count) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad import type");
            if (!wasm_grow((void **)&st->funcs, &st->func_cap, st->func_count + 1u, WASM_MAX_FUNCS, sizeof(WasmFunc))) {
                return wasm_fail(vm, WASM_ERR_OOM, "func table oom");
            }
            WasmFunc *f = &st->funcs[st->func_count++];
            mem_zero(f, sizeof(*f));
            f->type_idx  = tidx;
            f->is_import = 1;
            f->mod_name  = mod;
            f->fn_name   = name;
            st->import_func_count++;
        } else if (kind == WASM_KIND_TABLE) {
            WasmErr te = wasm_parse_table_desc(vm, st, r);
            if (te != WASM_OK) return te;
        } else if (kind == WASM_KIND_MEM) {
            WasmErr me = wasm_parse_mem_desc(vm, st, r, cap_pages);
            if (me != WASM_OK) return me;
        } else if (kind == WASM_KIND_GLOBAL) {
            u8 vt = 0u, mut = 0u;
            if (!wasm_read_byte(r, &vt) || !wasm_valtype_valid(vt) || !wasm_read_byte(r, &mut) || mut > 1u) {
                return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad import global");
            }
            if (!wasm_grow((void **)&st->globals, &st->global_cap, st->global_count + 1u, WASM_MAX_GLOBALS, sizeof(WasmGlobal))) {
                return wasm_fail(vm, WASM_ERR_OOM, "global table oom");
            }
            WasmGlobal *g = &st->globals[st->global_count++];
            mem_zero(g, sizeof(*g));
            g->type   = vt;
            g->is_mut = (b32)mut;
        } else {
            return wasm_fail(vm, WASM_ERR_BAD_BINARY, "unknown import kind");
        }
    }
    return WASM_OK;
}

static inline WasmErr wasm_parse_sec_func(WasmVm *vm, WasmState *st, WasmReader *r) {
    u32 cnt = 0u;
    if (!wasm_read_uleb32(r, &cnt) || cnt > WASM_MAX_FUNCS - st->func_count) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad func cnt");
    if (!wasm_grow((void **)&st->funcs, &st->func_cap, st->func_count + cnt, WASM_MAX_FUNCS, sizeof(WasmFunc))) {
        return wasm_fail(vm, WASM_ERR_OOM, "func table oom");
    }
    st->defined_func_count = cnt;
    for (u32 i = 0u; i < cnt; ++i) {
        u32 tidx = 0u;
        if (!wasm_read_uleb32(r, &tidx) || tidx >= st->type_count) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad func type");
        WasmFunc *f = &st->funcs[st->func_count++];
        mem_zero(f, sizeof(*f));
        f->type_idx = tidx;
    }
    return WASM_OK;
}

static inline WasmErr wasm_parse_sec_global(WasmVm *vm, WasmState *st, WasmReader *r) {
    u32 cnt = 0u;
    if (!wasm_read_uleb32(r, &cnt) || cnt > WASM_MAX_GLOBALS - st->global_count) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad globals");
    if (!wasm_grow((void **)&st->globals, &st->global_cap, st->global_count + cnt, WASM_MAX_GLOBALS, sizeof(WasmGlobal))) {
        return wasm_fail(vm, WASM_ERR_OOM, "global table oom");
    }
    for (u32 i = 0u; i < cnt; ++i) {
        u8 vt = 0u, mut = 0u;
        WasmVal init_v;
        if (!wasm_read_byte(r, &vt) || !wasm_valtype_valid(vt) || !wasm_read_byte(r, &mut) || mut > 1u) {
            return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad global header");
        }
        WasmErr ie = wasm_eval_init_expr(vm, st, r, vt, &init_v);
        if (ie != WASM_OK) return ie;
        WasmGlobal *g = &st->globals[st->global_count++];
        g->type   = vt;
        g->is_mut = (b32)mut;
        g->val    = init_v;
    }
    return WASM_OK;
}

static inline WasmErr wasm_parse_sec_export(WasmVm *vm, WasmState *st, WasmReader *r) {
    u32 cnt = 0u;
    if (!wasm_read_uleb32(r, &cnt) || cnt > WASM_MAX_EXPORTS) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad export count");
    if (cnt > 0u) {
        st->exports = (WasmExport *)os_mem_calloc(cnt, sizeof(WasmExport));
        if (!st->exports) return wasm_fail(vm, WASM_ERR_OOM, "export table oom");
    }
    st->export_count = cnt;
    for (u32 i = 0u; i < cnt; ++i) {
        Str name = STR_EMPTY;
        u8 kind = 0u;
        u32 idx = 0u;
        if (!wasm_read_str(r, &name) || !wasm_read_byte(r, &kind) || !wasm_read_uleb32(r, &idx)) {
            return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad export entry");
        }
        b32 ok = (kind == WASM_KIND_FUNC && idx < st->func_count) ||
                 (kind == WASM_KIND_TABLE && st->has_table && idx == 0u) ||
                 (kind == WASM_KIND_MEM && st->has_mem && idx == 0u) ||
                 (kind == WASM_KIND_GLOBAL && idx < st->global_count);
        if (!ok) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "export index out of range");
        st->exports[i].name = name;
        st->exports[i].kind = kind;
        st->exports[i].idx  = idx;
    }
    return WASM_OK;
}

static inline WasmErr wasm_parse_sec_elem(WasmVm *vm, WasmState *st, WasmReader *r) {
    u32 cnt = 0u;
    if (!wasm_read_uleb32(r, &cnt)) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad elem count");
    for (u32 i = 0u; i < cnt; ++i) {
        u32 tidx = 0u, n = 0u;
        WasmVal off_v;
        if (!wasm_read_uleb32(r, &tidx) || tidx != 0u || !st->has_table) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad elem tbl");
        WasmErr ie = wasm_eval_init_expr(vm, st, r, WASM_VAL_I32, &off_v);
        if (ie != WASM_OK) return ie;
        if (!wasm_read_uleb32(r, &n) || off_v.i < 0 || (u64)off_v.u + (u64)n > (u64)st->table_size) {
            return wasm_fail(vm, WASM_ERR_BAD_BINARY, "elem out of bounds");
        }
        for (u32 j = 0u; j < n; ++j) {
            u32 fidx = 0u;
            if (!wasm_read_uleb32(r, &fidx) || fidx >= st->func_count) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad elem func");
            st->table[off_v.u + j] = (i32)fidx;
        }
    }
    return WASM_OK;
}

static inline WasmErr wasm_parse_sec_code(WasmVm *vm, WasmState *st, WasmReader *r) {
    u32 cnt = 0u;
    if (!wasm_read_uleb32(r, &cnt) || cnt != st->defined_func_count) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "code mismatch");
    st->has_code = 1;
    for (u32 i = 0u; i < cnt; ++i) {
        u32 bsz = 0u, dcnt = 0u, loc_total = 0u;
        if (!wasm_read_uleb32(r, &bsz) || bsz > r->end - r->pos) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad body size");
        WasmReader br = { r->data, r->pos, r->pos + bsz };
        r->pos += bsz;
        if (!wasm_read_uleb32(&br, &dcnt)) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad local decl count");
        for (u32 d = 0u; d < dcnt; ++d) {
            u32 n = 0u;
            u8 vt = 0u;
            if (!wasm_read_uleb32(&br, &n) || !wasm_read_byte(&br, &vt) || !wasm_valtype_valid(vt)) {
                return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad local decl");
            }
            if (n > WASM_MAX_LOCALS - loc_total) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "too many locals");
            loc_total += n;
        }
        if (br.pos >= br.end) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "empty function body");
        u32 fn_idx = st->import_func_count + i;
        st->funcs[fn_idx].local_cnt = loc_total;
        st->funcs[fn_idx].code_off  = br.pos;
        st->funcs[fn_idx].code_len  = br.end - br.pos;
        WasmErr ve = wasm_validate_body(vm, st, fn_idx);
        if (ve != WASM_OK) return ve;
    }
    return WASM_OK;
}

static inline WasmErr wasm_parse_sec_data(WasmVm *vm, WasmState *st, WasmReader *r) {
    u32 cnt = 0u;
    if (!wasm_read_uleb32(r, &cnt)) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad data count");
    for (u32 i = 0u; i < cnt; ++i) {
        u32 midx = 0u, len = 0u;
        WasmVal off_v;
        const u8 *src = 0;
        if (!wasm_read_uleb32(r, &midx) || midx != 0u || !st->has_mem) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad data mem");
        WasmErr ie = wasm_eval_init_expr(vm, st, r, WASM_VAL_I32, &off_v);
        if (ie != WASM_OK) return ie;
        if (!wasm_read_uleb32(r, &len) || !wasm_read_bytes(r, len, &src)) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad data bytes");
        if ((u64)off_v.u > (u64)vm->mem_size || (usize)len > vm->mem_size - (usize)off_v.u) {
            return wasm_fail(vm, WASM_ERR_OOB_MEMORY, "data segment out of bounds");
        }
        if (len > 0u) mem_copy(vm->mem + off_v.u, src, (usize)len);
    }
    return WASM_OK;
}

static inline WasmErr wasm_parse_sec_misc(WasmVm *vm, WasmState *st, u8 sec_id,
                                          WasmReader *sr, u32 cap_pages) {
    if (sec_id == WASM_SEC_TABLE || sec_id == WASM_SEC_MEMORY) {
        u32 n = 0u;
        if (!wasm_read_uleb32(sr, &n) || n > 1u) return wasm_fail(vm, WASM_ERR_UNSUPPORTED, "invalid table/mem count");
        if (n == 0u) return WASM_OK;
        return (sec_id == WASM_SEC_TABLE) ? wasm_parse_table_desc(vm, st, sr)
                                          : wasm_parse_mem_desc(vm, st, sr, cap_pages);
    }
    u32 sidx = 0u;
    if (!wasm_read_uleb32(sr, &sidx) || sidx >= st->func_count) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad start func");
    const WasmFuncType *sft = &st->types[st->funcs[sidx].type_idx];
    if (sft->param_cnt != 0u || sft->ret_cnt != 0u) return wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad start sig");
    st->start_func = (i32)sidx;
    return WASM_OK;
}

/* ---- Public VM Lifecycle, Host Binding & Linear Memory API ---- */

static inline void wasm_vm_free(WasmVm *vm) {
    if (!vm) return;
    WasmState *st = (WasmState *)vm->internal;
    if (st) {
        void *ptrs[] = {
            st->mod_bytes, st->types, st->type_pool, st->funcs, st->globals,
            st->exports, st->table, st->ctrls, st->val_stack, st->ctrl_stack,
            st->call_stack, st->host_args, st->host_rets, st,
        };
        for (isize i = 0; i < countof(ptrs); ++i) os_mem_free(ptrs[i]);
    }
    os_mem_free(vm->mem);
    mem_zero(vm, sizeof(*vm));
    vm->trap_func = IDX_NONE;
}

static inline WasmErr wasm_load_abort(WasmVm *vm, WasmErr err) {
    char saved_msg[WASM_ERR_MSG_CAP] = {0};
    cstr_copy_cstr(saved_msg, WASM_ERR_MSG_CAP, vm->err_msg);
    i32 saved_fn = vm->trap_func;
    u32 saved_pc = vm->trap_pc;
    wasm_vm_free(vm);
    return wasm_trap(vm, err, saved_fn, saved_pc, saved_msg);
}

static inline WasmErr wasm_vm_load(WasmVm *vm, const u8 *wasm_bytes, isize wasm_len,
                                   u32 max_mem_pages) {
    if (!vm) return WASM_ERR_BAD_ARGS;
    mem_zero(vm, sizeof(*vm));
    vm->trap_func = IDX_NONE;
    if (!wasm_bytes || wasm_len < WASM_HEADER_LEN) return wasm_fail(vm, WASM_ERR_BAD_MAGIC, "short wasm header");
    if (wasm_len > WASM_MAX_MODULE_LEN) return wasm_fail(vm, WASM_ERR_OOM, "wasm module exceeds size cap");
    static const u8 kMagic[WASM_HEADER_LEN] = {
        WASM_MAGIC_0, WASM_MAGIC_1, WASM_MAGIC_2, WASM_MAGIC_3,
        WASM_VER_0,   WASM_VER_1,   WASM_VER_2,   WASM_VER_3,
    };
    if (!mem_eq(wasm_bytes, kMagic, WASM_HEADER_LEN)) return wasm_fail(vm, WASM_ERR_BAD_MAGIC, "bad wasm magic");

    WasmState *st = (WasmState *)os_mem_calloc(1u, sizeof(WasmState));
    if (!st) return wasm_fail(vm, WASM_ERR_OOM, "vm state oom");
    vm->internal   = st;
    st->start_func = IDX_NONE;
    st->mod_len    = (u32)wasm_len;
    st->mod_bytes  = (u8 *)os_mem_alloc((usize)wasm_len);
    st->val_stack  = (WasmVal *)os_mem_calloc(WASM_VAL_STACK_CAP, sizeof(WasmVal));
    st->ctrl_stack = (WasmCtrlFrame *)os_mem_calloc(WASM_CTRL_STACK_CAP, sizeof(WasmCtrlFrame));
    st->call_stack = (WasmCallFrame *)os_mem_calloc(WASM_CALL_STACK_CAP, sizeof(WasmCallFrame));
    st->host_args  = (WasmVal *)os_mem_calloc(WASM_MAX_PARAMS, sizeof(WasmVal));
    st->host_rets  = (WasmVal *)os_mem_calloc(WASM_MAX_RETS, sizeof(WasmVal));
    if (!st->mod_bytes || !st->val_stack || !st->ctrl_stack || !st->call_stack ||
        !st->host_args || !st->host_rets) {
        return wasm_load_abort(vm, wasm_fail(vm, WASM_ERR_OOM, "vm buffers oom"));
    }
    mem_copy(st->mod_bytes, wasm_bytes, (usize)wasm_len);

    WasmReader r = { st->mod_bytes, (u32)WASM_HEADER_LEN, st->mod_len };
    u8 last_sec = 0u;
    while (r.pos < r.end) {
        u8 sec_id = 0u;
        u32 sec_sz = 0u;
        if (!wasm_read_byte(&r, &sec_id) || !wasm_read_uleb32(&r, &sec_sz) || sec_sz > r.end - r.pos) {
            return wasm_load_abort(vm, wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad section header"));
        }
        WasmReader sr = { r.data, r.pos, r.pos + sec_sz };
        r.pos += sec_sz;
        if (sec_id == WASM_SEC_CUSTOM) {
            Str cname = STR_EMPTY;
            if (!wasm_read_str(&sr, &cname)) return wasm_load_abort(vm, wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad custom"));
            continue;
        }
        if (sec_id > WASM_SEC_DATA || sec_id <= last_sec) {
            return wasm_load_abort(vm, wasm_fail(vm, WASM_ERR_BAD_BINARY, "bad section order"));
        }
        last_sec = sec_id;
        WasmErr se = (sec_id == WASM_SEC_TYPE)     ? wasm_parse_sec_type(vm, st, &sr)
                   : (sec_id == WASM_SEC_IMPORT)   ? wasm_parse_sec_import(vm, st, &sr, max_mem_pages)
                   : (sec_id == WASM_SEC_FUNCTION) ? wasm_parse_sec_func(vm, st, &sr)
                   : (sec_id == WASM_SEC_GLOBAL)   ? wasm_parse_sec_global(vm, st, &sr)
                   : (sec_id == WASM_SEC_EXPORT)   ? wasm_parse_sec_export(vm, st, &sr)
                   : (sec_id == WASM_SEC_ELEMENT)  ? wasm_parse_sec_elem(vm, st, &sr)
                   : (sec_id == WASM_SEC_CODE)     ? wasm_parse_sec_code(vm, st, &sr)
                   : (sec_id == WASM_SEC_DATA)     ? wasm_parse_sec_data(vm, st, &sr)
                   : wasm_parse_sec_misc(vm, st, sec_id, &sr, max_mem_pages);
        if (se != WASM_OK) return wasm_load_abort(vm, se);
        if (sr.pos != sr.end) return wasm_load_abort(vm, wasm_fail(vm, WASM_ERR_BAD_BINARY, "trailing section bytes"));
    }

    if (st->defined_func_count > 0u && !st->has_code) {
        return wasm_load_abort(vm, wasm_fail(vm, WASM_ERR_BAD_BINARY, "missing code section"));
    }
    if (st->start_func >= 0 && st->import_func_count == 0u) {
        st->start_ran = 1;
        WasmErr se = wasm_vm_call(vm, st->start_func, WASM_START_FUEL, 0, 0, 0, 0);
        if (se != WASM_OK) return wasm_load_abort(vm, se);
    }
    return WASM_OK;
}

static inline WasmErr wasm_vm_bind_host(WasmVm *vm, Str mod_name, Str fn_name,
                                        WasmHostFn fn, void *user_ctx) {
    if (!vm || !vm->internal || !fn) return wasm_fail(vm, WASM_ERR_BAD_ARGS, "invalid host binding");
    WasmState *st = (WasmState *)vm->internal;
    b32 matched = 0;
    for (u32 i = 0u; i < st->import_func_count; ++i) {
        if (str_eq(st->funcs[i].mod_name, mod_name) && str_eq(st->funcs[i].fn_name, fn_name)) {
            st->funcs[i].host_fn  = fn;
            st->funcs[i].host_ctx = user_ctx;
            matched = 1;
        }
    }
    return matched ? WASM_OK : wasm_fail(vm, WASM_ERR_MISSING_IMPORT, "import not found");
}

static inline i32 wasm_vm_find_export_func(const WasmVm *vm, Str name) {
    if (!vm || !vm->internal) return IDX_NONE;
    const WasmState *st = (const WasmState *)vm->internal;
    for (u32 i = 0u; i < st->export_count; ++i) {
        if (st->exports[i].kind == WASM_KIND_FUNC && str_eq(st->exports[i].name, name)) {
            return (i32)st->exports[i].idx;
        }
    }
    return IDX_NONE;
}

static inline b32 wasm_mem_range_ok(const WasmVm *vm, u32 addr, const void *buf, usize len) {
    if (!vm || (u64)addr > (u64)vm->mem_size || len > vm->mem_size - (usize)addr) return 0;
    return (len == 0u) || (vm->mem != 0 && buf != 0);
}

static inline b32 wasm_vm_mem_read(const WasmVm *vm, u32 addr, void *dst, usize len) {
    if (!wasm_mem_range_ok(vm, addr, dst, len)) return 0;
    if (len > 0u) mem_copy(dst, vm->mem + addr, len);
    return 1;
}

static inline b32 wasm_vm_mem_write(WasmVm *vm, u32 addr, const void *src, usize len) {
    if (!wasm_mem_range_ok(vm, addr, src, len)) return 0;
    if (len > 0u) mem_copy(vm->mem + addr, src, len);
    return 1;
}

#include "base_wasm_exec.h"
