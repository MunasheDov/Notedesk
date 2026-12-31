#pragma once

/*
 * base_wasm_exec.h — Fuel-Metered WebAssembly 1.0 MVP Bytecode Interpreter.
 *
 * Included at the bottom of base/base_wasm.h.
 * Zero libc/POSIX, zero math.h, zero UBSan issues (unsigned wrap arithmetic,
 * UB-free shifts/rotates, mem_copy unaligned loads/stores, freestanding Newton sqrt).
 */

/* ---- Freestanding Integer & IEEE-754 Float Constants ---- */

enum {
    WASM_BITS_32       = 32u,
    WASM_MASK_32       = 31u,
    WASM_BITS_64       = 64u,
    WASM_MASK_64       = 63u,
    WASM_F32_SIGN_BIT  = 0x80000000u,
    WASM_F32_QNAN      = 0x7FC00000u,
    WASM_SQRT_ITERS    = 8,
    WASM_SELECT_ARITY  = 3u,
};

static const u64 WASM_MSB_64          = 0x8000000000000000ull;
static const u64 WASM_F64_SIGN_BIT    = 0x8000000000000000ull;
static const u64 WASM_F64_QNAN        = 0x7FF8000000000000ull;
static const u64 WASM_F64_POS_INF     = 0x7FF0000000000000ull;
static const u64 WASM_F64_HALF_BIAS   = 0x1FF8000000000000ull;

static const f32 WASM_F32_I32_MIN     = -2147483648.0f;
static const f32 WASM_F32_I32_MAX     = 2147483648.0f;
static const f32 WASM_F32_U32_MAX     = 4294967296.0f;
static const f32 WASM_F32_I64_MIN     = -9223372036854775808.0f;
static const f32 WASM_F32_I64_MAX     = 9223372036854775808.0f;
static const f32 WASM_F32_U64_MAX     = 18446744073709551616.0f;

static const f64 WASM_F64_HALF        = 0.5;
static const f64 WASM_F64_INT_LIM     = 4503599627370496.0;
static const f64 WASM_F64_MIN_NORM    = 2.2250738585072014e-308;
static const f64 WASM_F64_SUB_SCALE   = 18014398509481984.0;
static const f64 WASM_F64_SUB_INV     = 7.450580596923828125e-9;
static const f64 WASM_F64_I32_MIN_EX  = -2147483649.0;
static const f64 WASM_F64_I32_MAX     = 2147483648.0;
static const f64 WASM_F64_U32_MAX     = 4294967296.0;
static const f64 WASM_F64_I64_MIN     = -9223372036854775808.0;
static const f64 WASM_F64_I64_MAX     = 9223372036854775808.0;
static const f64 WASM_F64_U64_MAX     = 18446744073709551616.0;

/* ---- Freestanding Bit & IEEE-754 Float Helpers ---- */

static inline u32 wasm_f32_bits(f32 x) {
    u32 b = 0u;
    mem_copy(&b, &x, sizeof(b));
    return b;
}

static inline f32 wasm_bits_f32(u32 b) {
    f32 x = 0.0f;
    mem_copy(&x, &b, sizeof(x));
    return x;
}

static inline u64 wasm_f64_bits(f64 x) {
    u64 b = 0u;
    mem_copy(&b, &x, sizeof(b));
    return b;
}

static inline f64 wasm_bits_f64(u64 b) {
    f64 x = 0.0;
    mem_copy(&x, &b, sizeof(x));
    return x;
}

static inline u64 wasm_clz64(u64 x) {
    if (x == 0u) return WASM_BITS_64;
    u64 n = 0u;
    while ((x & WASM_MSB_64) == 0u) {
        n++;
        x <<= 1u;
    }
    return n;
}

static inline u64 wasm_ctz64(u64 x) {
    if (x == 0u) return WASM_BITS_64;
    u64 n = 0u;
    while ((x & 1u) == 0u) {
        n++;
        x >>= 1u;
    }
    return n;
}

static inline u64 wasm_popcnt64(u64 x) {
    u64 n = 0u;
    while (x != 0u) {
        x &= (x - 1u);
        n++;
    }
    return n;
}

static inline i32 wasm_shr_s32(i32 a, u32 b) {
    u32 s = b & WASM_MASK_32;
    u32 ua = (u32)a;
    return (a < 0 && s > 0u) ? (i32)((ua >> s) | (~0u << (WASM_BITS_32 - s))) : (i32)(ua >> s);
}

static inline i64 wasm_shr_s64(i64 a, u64 b) {
    u64 s = b & WASM_MASK_64;
    u64 ua = (u64)a;
    return (a < 0 && s > 0u) ? (i64)((ua >> s) | (~0ull << (WASM_BITS_64 - s))) : (i64)(ua >> s);
}

static inline u32 wasm_rotl32(u32 a, u32 b) {
    u32 s = b & WASM_MASK_32;
    return (s == 0u) ? a : ((a << s) | (a >> (WASM_BITS_32 - s)));
}

static inline u32 wasm_rotr32(u32 a, u32 b) {
    u32 s = b & WASM_MASK_32;
    return (s == 0u) ? a : ((a >> s) | (a << (WASM_BITS_32 - s)));
}

static inline u64 wasm_rotl64(u64 a, u64 b) {
    u64 s = b & WASM_MASK_64;
    return (s == 0u) ? a : ((a << s) | (a >> (WASM_BITS_64 - s)));
}

static inline u64 wasm_rotr64(u64 a, u64 b) {
    u64 s = b & WASM_MASK_64;
    return (s == 0u) ? a : ((a >> s) | (a << (WASM_BITS_64 - s)));
}

static inline f32 wasm_f32_copysign(f32 a, f32 b) {
    return wasm_bits_f32((wasm_f32_bits(a) & ~WASM_F32_SIGN_BIT) |
                         (wasm_f32_bits(b) & WASM_F32_SIGN_BIT));
}

static inline f64 wasm_f64_abs(f64 x) {
    return wasm_bits_f64(wasm_f64_bits(x) & ~WASM_F64_SIGN_BIT);
}

static inline f64 wasm_f64_copysign(f64 a, f64 b) {
    return wasm_bits_f64((wasm_f64_bits(a) & ~WASM_F64_SIGN_BIT) |
                         (wasm_f64_bits(b) & WASM_F64_SIGN_BIT));
}

static inline f64 wasm_f64_trunc(f64 x) {
    if (x != x || wasm_f64_abs(x) >= WASM_F64_INT_LIM) return x;
    f64 r = (f64)(i64)x;
    return (r == 0.0) ? wasm_f64_copysign(0.0, x) : r;
}

static inline f64 wasm_f64_floor(f64 x) {
    if (x != x || wasm_f64_abs(x) >= WASM_F64_INT_LIM) return x;
    f64 t = wasm_f64_trunc(x);
    return (x < t) ? (t - 1.0) : t;
}

static inline f64 wasm_f64_ceil(f64 x) {
    if (x != x || wasm_f64_abs(x) >= WASM_F64_INT_LIM) return x;
    f64 t = wasm_f64_trunc(x);
    f64 r = (x > t) ? (t + 1.0) : t;
    return (r == 0.0) ? wasm_f64_copysign(0.0, x) : r;
}

static inline f64 wasm_f64_nearest(f64 x) {
    if (x != x || wasm_f64_abs(x) >= WASM_F64_INT_LIM) return x;
    f64 t = wasm_f64_trunc(x);
    f64 d = x - t;
    f64 ad = wasm_f64_abs(d);
    if (ad > WASM_F64_HALF || (ad == WASM_F64_HALF && (((i64)t) & 1) != 0)) {
        t += (d > 0.0) ? 1.0 : -1.0;
    }
    return (t == 0.0) ? wasm_f64_copysign(0.0, x) : t;
}

static inline f64 wasm_f64_sqrt(f64 x) {
    if (x != x || x < 0.0) return wasm_bits_f64(WASM_F64_QNAN);
    if (x == 0.0) return x;
    u64 bx = wasm_f64_bits(x);
    if (bx == WASM_F64_POS_INF) return x;
    f64 scale = 1.0;
    if (x < WASM_F64_MIN_NORM) {
        x *= WASM_F64_SUB_SCALE;
        scale = WASM_F64_SUB_INV;
        bx = wasm_f64_bits(x);
    }
    f64 g = wasm_bits_f64((bx >> 1u) + WASM_F64_HALF_BIAS);
    for (i32 k = 0; k < WASM_SQRT_ITERS; ++k) g = WASM_F64_HALF * (g + x / g);
    return g * scale;
}

static inline f64 wasm_f64_minmax(f64 a, f64 b, b32 is_max) {
    if (a != a || b != b) return wasm_bits_f64(WASM_F64_QNAN);
    if (a == b) {
        b32 a_neg = (wasm_f64_bits(a) & WASM_F64_SIGN_BIT) != 0u;
        return (is_max ? !a_neg : a_neg) ? a : b;
    }
    return (is_max ? (a > b) : (a < b)) ? a : b;
}

/* ---- Control-Flow, Signature & Memory Execution Helpers ---- */

static inline const WasmCtrlEntry *wasm_find_ctrl(const WasmState *st, const WasmFunc *fn, u32 pc) {
    u32 lo = fn->ctrl_off;
    u32 hi = fn->ctrl_off + fn->ctrl_cnt;
    while (lo < hi) {
        u32 mid = lo + ((hi - lo) >> 1u);
        u32 spc = st->ctrls[mid].start_pc;
        if (spc == pc) return &st->ctrls[mid];
        if (spc < pc) lo = mid + 1u;
        else hi = mid;
    }
    return 0;
}

static inline b32 wasm_types_match(const WasmState *st, u32 t1, u32 t2) {
    if (t1 == t2) return 1;
    const WasmFuncType *a = &st->types[t1];
    const WasmFuncType *b = &st->types[t2];
    if (a->param_cnt != b->param_cnt || a->ret_cnt != b->ret_cnt) return 0;
    if (a->param_cnt > 0u && !mem_eq(st->type_pool + a->param_off, st->type_pool + b->param_off, a->param_cnt)) return 0;
    if (a->ret_cnt > 0u && !mem_eq(st->type_pool + a->ret_off, st->type_pool + b->ret_off, a->ret_cnt)) return 0;
    return 1;
}

static inline u16 wasm_ld_u16(const u8 *p) {
    u16 v = 0u;
    mem_copy(&v, p, sizeof(v));
    return v;
}

static inline u32 wasm_ld_u32(const u8 *p) {
    u32 v = 0u;
    mem_copy(&v, p, sizeof(v));
    return v;
}

static inline WasmErr wasm_exec_load(const WasmVm *vm, u8 op, u32 base, u32 offset, WasmVal *out) {
    static const u8 kLdW[] = { 4u, 8u, 4u, 8u, 1u, 1u, 2u, 2u, 1u, 1u, 2u, 2u, 4u, 4u };
    u32 w = kLdW[op - WASM_OP_I32_LOAD];
    u64 ea = (u64)base + (u64)offset;
    if (!vm->mem || ea + (u64)w > (u64)vm->mem_size) return WASM_ERR_OOB_MEMORY;
    const u8 *src = vm->mem + (usize)ea;
    out->ul = 0u;
    switch (op) {
    case WASM_OP_I32_LOAD:     out->u  = wasm_ld_u32(src); return WASM_OK;
    case WASM_OP_I64_LOAD:     mem_copy(&out->ul, src, sizeof(u64)); return WASM_OK;
    case WASM_OP_F32_LOAD:     mem_copy(&out->f, src, sizeof(f32)); return WASM_OK;
    case WASM_OP_F64_LOAD:     mem_copy(&out->d, src, sizeof(f64)); return WASM_OK;
    case WASM_OP_I32_LOAD8_S:  out->i  = (i32)(i8)src[0]; return WASM_OK;
    case WASM_OP_I32_LOAD8_U:  out->u  = (u32)src[0]; return WASM_OK;
    case WASM_OP_I32_LOAD16_S: out->i  = (i32)(i16)wasm_ld_u16(src); return WASM_OK;
    case WASM_OP_I32_LOAD16_U: out->u  = (u32)wasm_ld_u16(src); return WASM_OK;
    case WASM_OP_I64_LOAD8_S:  out->l  = (i64)(i8)src[0]; return WASM_OK;
    case WASM_OP_I64_LOAD8_U:  out->ul = (u64)src[0]; return WASM_OK;
    case WASM_OP_I64_LOAD16_S: out->l  = (i64)(i16)wasm_ld_u16(src); return WASM_OK;
    case WASM_OP_I64_LOAD16_U: out->ul = (u64)wasm_ld_u16(src); return WASM_OK;
    case WASM_OP_I64_LOAD32_S: out->l  = (i64)(i32)wasm_ld_u32(src); return WASM_OK;
    case WASM_OP_I64_LOAD32_U: out->ul = (u64)wasm_ld_u32(src); return WASM_OK;
    default: return WASM_ERR_TRAP;
    }
}

static inline WasmErr wasm_exec_store(WasmVm *vm, u8 op, u32 base, u32 offset, WasmVal val) {
    static const u8 kStW[] = { 4u, 8u, 4u, 8u, 1u, 2u, 1u, 2u, 4u };
    u32 w = kStW[op - WASM_OP_I32_STORE];
    u64 ea = (u64)base + (u64)offset;
    if (!vm->mem || ea + (u64)w > (u64)vm->mem_size) return WASM_ERR_OOB_MEMORY;
    u8 *dst = vm->mem + (usize)ea;
    if (op == WASM_OP_I32_STORE || op == WASM_OP_F32_STORE) {
        u32 v = (op == WASM_OP_I32_STORE) ? val.u : wasm_f32_bits(val.f);
        mem_copy(dst, &v, sizeof(v));
    } else if (op == WASM_OP_I64_STORE || op == WASM_OP_F64_STORE) {
        u64 v = (op == WASM_OP_I64_STORE) ? val.ul : wasm_f64_bits(val.d);
        mem_copy(dst, &v, sizeof(v));
    } else if (op == WASM_OP_I32_STORE8 || op == WASM_OP_I64_STORE8) {
        dst[0] = (u8)((op == WASM_OP_I32_STORE8) ? val.u : (u32)val.ul);
    } else if (op == WASM_OP_I32_STORE16 || op == WASM_OP_I64_STORE16) {
        u16 v = (u16)((op == WASM_OP_I32_STORE16) ? val.u : (u32)val.ul);
        mem_copy(dst, &v, sizeof(v));
    } else if (op == WASM_OP_I64_STORE32) {
        u32 v = (u32)val.ul;
        mem_copy(dst, &v, sizeof(v));
    } else {
        return WASM_ERR_TRAP;
    }
    return WASM_OK;
}

static inline i32 wasm_mem_grow(WasmVm *vm, const WasmState *st, u32 delta) {
    if (!st->has_mem) return IDX_NONE;
    u32 old_p = vm->mem_pages;
    if (delta == 0u) return (i32)old_p;
    if (delta > vm->mem_max_pages - old_p) return IDX_NONE;
    u32 new_p = old_p + delta;
    usize new_sz = (usize)new_p * (usize)WASM_PAGE_SIZE;
    u8 *nm = (u8 *)os_mem_realloc(vm->mem, new_sz);
    if (!nm) return IDX_NONE;
    mem_zero(nm + vm->mem_size, new_sz - vm->mem_size);
    vm->mem       = nm;
    vm->mem_size  = new_sz;
    vm->mem_pages = new_p;
    return (i32)old_p;
}

/* ---- Pure Numeric Dispatch Helpers (0 UBSan Issues) ---- */

static inline WasmVal wasm_exec_cmp(u8 op, WasmVal a, WasmVal b) {
    b32 r = 0;
    if (op >= WASM_OP_I32_EQ && op <= WASM_OP_I32_GE_U) {
        if (op == WASM_OP_I32_EQ) r = (a.u == b.u);
        else if (op == WASM_OP_I32_NE) r = (a.u != b.u);
        else if (op == WASM_OP_I32_LT_S) r = (a.i < b.i);
        else if (op == WASM_OP_I32_LT_U) r = (a.u < b.u);
        else if (op == WASM_OP_I32_GT_S) r = (a.i > b.i);
        else if (op == WASM_OP_I32_GT_U) r = (a.u > b.u);
        else if (op == WASM_OP_I32_LE_S) r = (a.i <= b.i);
        else if (op == WASM_OP_I32_LE_U) r = (a.u <= b.u);
        else if (op == WASM_OP_I32_GE_S) r = (a.i >= b.i);
        else r = (a.u >= b.u);
    } else if (op >= WASM_OP_I64_EQ && op <= WASM_OP_I64_GE_U) {
        if (op == WASM_OP_I64_EQ) r = (a.ul == b.ul);
        else if (op == WASM_OP_I64_NE) r = (a.ul != b.ul);
        else if (op == WASM_OP_I64_LT_S) r = (a.l < b.l);
        else if (op == WASM_OP_I64_LT_U) r = (a.ul < b.ul);
        else if (op == WASM_OP_I64_GT_S) r = (a.l > b.l);
        else if (op == WASM_OP_I64_GT_U) r = (a.ul > b.ul);
        else if (op == WASM_OP_I64_LE_S) r = (a.l <= b.l);
        else if (op == WASM_OP_I64_LE_U) r = (a.ul <= b.ul);
        else if (op == WASM_OP_I64_GE_S) r = (a.l >= b.l);
        else r = (a.ul >= b.ul);
    } else if (op >= WASM_OP_F32_EQ && op <= WASM_OP_F32_GE) {
        if (op == WASM_OP_F32_EQ) r = (a.f == b.f);
        else if (op == WASM_OP_F32_NE) r = (a.f != b.f);
        else if (op == WASM_OP_F32_LT) r = (a.f < b.f);
        else if (op == WASM_OP_F32_GT) r = (a.f > b.f);
        else if (op == WASM_OP_F32_LE) r = (a.f <= b.f);
        else r = (a.f >= b.f);
    } else {
        if (op == WASM_OP_F64_EQ) r = (a.d == b.d);
        else if (op == WASM_OP_F64_NE) r = (a.d != b.d);
        else if (op == WASM_OP_F64_LT) r = (a.d < b.d);
        else if (op == WASM_OP_F64_GT) r = (a.d > b.d);
        else if (op == WASM_OP_F64_LE) r = (a.d <= b.d);
        else r = (a.d >= b.d);
    }
    WasmVal out;
    out.ul = 0u;
    out.i  = r ? 1 : 0;
    return out;
}

static inline WasmErr wasm_exec_bin(u8 op, WasmVal a, WasmVal b, WasmVal *out) {
    out->ul = 0u;
    switch (op) {
    case WASM_OP_I32_ADD:   out->u = a.u + b.u; return WASM_OK;
    case WASM_OP_I32_SUB:   out->u = a.u - b.u; return WASM_OK;
    case WASM_OP_I32_MUL:   out->u = a.u * b.u; return WASM_OK;
    case WASM_OP_I32_DIV_S:
        if (b.i == 0) return WASM_ERR_DIV_ZERO;
        if (a.i == I32_MIN && b.i == -1) return WASM_ERR_INT_OVERFLOW;
        out->i = a.i / b.i;
        return WASM_OK;
    case WASM_OP_I32_DIV_U:
        if (b.u == 0u) return WASM_ERR_DIV_ZERO;
        out->u = a.u / b.u;
        return WASM_OK;
    case WASM_OP_I32_REM_S:
        if (b.i == 0) return WASM_ERR_DIV_ZERO;
        out->i = (a.i == I32_MIN && b.i == -1) ? 0 : (a.i % b.i);
        return WASM_OK;
    case WASM_OP_I32_REM_U:
        if (b.u == 0u) return WASM_ERR_DIV_ZERO;
        out->u = a.u % b.u;
        return WASM_OK;
    case WASM_OP_I32_AND:   out->u = a.u & b.u; return WASM_OK;
    case WASM_OP_I32_OR:    out->u = a.u | b.u; return WASM_OK;
    case WASM_OP_I32_XOR:   out->u = a.u ^ b.u; return WASM_OK;
    case WASM_OP_I32_SHL:   out->u = a.u << (b.u & WASM_MASK_32); return WASM_OK;
    case WASM_OP_I32_SHR_S: out->i = wasm_shr_s32(a.i, b.u); return WASM_OK;
    case WASM_OP_I32_SHR_U: out->u = a.u >> (b.u & WASM_MASK_32); return WASM_OK;
    case WASM_OP_I32_ROTL:  out->u = wasm_rotl32(a.u, b.u); return WASM_OK;
    case WASM_OP_I32_ROTR:  out->u = wasm_rotr32(a.u, b.u); return WASM_OK;
    case WASM_OP_I64_ADD:   out->ul = a.ul + b.ul; return WASM_OK;
    case WASM_OP_I64_SUB:   out->ul = a.ul - b.ul; return WASM_OK;
    case WASM_OP_I64_MUL:   out->ul = a.ul * b.ul; return WASM_OK;
    case WASM_OP_I64_DIV_S:
        if (b.l == 0) return WASM_ERR_DIV_ZERO;
        if (a.l == I64_MIN && b.l == -1) return WASM_ERR_INT_OVERFLOW;
        out->l = a.l / b.l;
        return WASM_OK;
    case WASM_OP_I64_DIV_U:
        if (b.ul == 0u) return WASM_ERR_DIV_ZERO;
        out->ul = a.ul / b.ul;
        return WASM_OK;
    case WASM_OP_I64_REM_S:
        if (b.l == 0) return WASM_ERR_DIV_ZERO;
        out->l = (a.l == I64_MIN && b.l == -1) ? 0 : (a.l % b.l);
        return WASM_OK;
    case WASM_OP_I64_REM_U:
        if (b.ul == 0u) return WASM_ERR_DIV_ZERO;
        out->ul = a.ul % b.ul;
        return WASM_OK;
    case WASM_OP_I64_AND:      out->ul = a.ul & b.ul; return WASM_OK;
    case WASM_OP_I64_OR:       out->ul = a.ul | b.ul; return WASM_OK;
    case WASM_OP_I64_XOR:      out->ul = a.ul ^ b.ul; return WASM_OK;
    case WASM_OP_I64_SHL:      out->ul = a.ul << (b.ul & WASM_MASK_64); return WASM_OK;
    case WASM_OP_I64_SHR_S:    out->l  = wasm_shr_s64(a.l, b.ul); return WASM_OK;
    case WASM_OP_I64_SHR_U:    out->ul = a.ul >> (b.ul & WASM_MASK_64); return WASM_OK;
    case WASM_OP_I64_ROTL:     out->ul = wasm_rotl64(a.ul, b.ul); return WASM_OK;
    case WASM_OP_I64_ROTR:     out->ul = wasm_rotr64(a.ul, b.ul); return WASM_OK;
    case WASM_OP_F32_ADD:      out->f  = a.f + b.f; return WASM_OK;
    case WASM_OP_F32_SUB:      out->f  = a.f - b.f; return WASM_OK;
    case WASM_OP_F32_MUL:      out->f  = a.f * b.f; return WASM_OK;
    case WASM_OP_F32_DIV:      out->f  = a.f / b.f; return WASM_OK;
    case WASM_OP_F32_MIN:      out->f  = (f32)wasm_f64_minmax((f64)a.f, (f64)b.f, 0); return WASM_OK;
    case WASM_OP_F32_MAX:      out->f  = (f32)wasm_f64_minmax((f64)a.f, (f64)b.f, 1); return WASM_OK;
    case WASM_OP_F32_COPYSIGN: out->f  = wasm_f32_copysign(a.f, b.f); return WASM_OK;
    case WASM_OP_F64_ADD:      out->d  = a.d + b.d; return WASM_OK;
    case WASM_OP_F64_SUB:      out->d  = a.d - b.d; return WASM_OK;
    case WASM_OP_F64_MUL:      out->d  = a.d * b.d; return WASM_OK;
    case WASM_OP_F64_DIV:      out->d  = a.d / b.d; return WASM_OK;
    case WASM_OP_F64_MIN:      out->d  = wasm_f64_minmax(a.d, b.d, 0); return WASM_OK;
    case WASM_OP_F64_MAX:      out->d  = wasm_f64_minmax(a.d, b.d, 1); return WASM_OK;
    case WASM_OP_F64_COPYSIGN: out->d  = wasm_f64_copysign(a.d, b.d); return WASM_OK;
    default: return WASM_ERR_TRAP;
    }
}

static inline WasmErr wasm_exec_unary(u8 op, WasmVal a, WasmVal *out) {
    out->ul = 0u;
    switch (op) {
    case WASM_OP_I32_EQZ:      out->i  = (a.u == 0u) ? 1 : 0; return WASM_OK;
    case WASM_OP_I64_EQZ:      out->i  = (a.ul == 0u) ? 1 : 0; return WASM_OK;
    case WASM_OP_I32_CLZ:      out->u  = (u32)wasm_clz64((u64)a.u) - WASM_BITS_32; return WASM_OK;
    case WASM_OP_I32_CTZ:      out->u  = (a.u == 0u) ? WASM_BITS_32 : (u32)wasm_ctz64((u64)a.u); return WASM_OK;
    case WASM_OP_I32_POPCNT:   out->u  = (u32)wasm_popcnt64((u64)a.u); return WASM_OK;
    case WASM_OP_I64_CLZ:      out->ul = wasm_clz64(a.ul); return WASM_OK;
    case WASM_OP_I64_CTZ:      out->ul = wasm_ctz64(a.ul); return WASM_OK;
    case WASM_OP_I64_POPCNT:   out->ul = wasm_popcnt64(a.ul); return WASM_OK;
    case WASM_OP_F32_ABS:      out->f  = wasm_bits_f32(wasm_f32_bits(a.f) & ~WASM_F32_SIGN_BIT); return WASM_OK;
    case WASM_OP_F32_NEG:      out->f  = wasm_bits_f32(wasm_f32_bits(a.f) ^ WASM_F32_SIGN_BIT); return WASM_OK;
    case WASM_OP_F32_CEIL:     out->f  = (f32)wasm_f64_ceil((f64)a.f); return WASM_OK;
    case WASM_OP_F32_FLOOR:    out->f  = (f32)wasm_f64_floor((f64)a.f); return WASM_OK;
    case WASM_OP_F32_TRUNC:    out->f  = (f32)wasm_f64_trunc((f64)a.f); return WASM_OK;
    case WASM_OP_F32_NEAREST:  out->f  = (f32)wasm_f64_nearest((f64)a.f); return WASM_OK;
    case WASM_OP_F32_SQRT:
        out->f = (a.f != a.f || a.f < 0.0f) ? wasm_bits_f32(WASM_F32_QNAN)
               : ((a.f == 0.0f) ? a.f : (f32)wasm_f64_sqrt((f64)a.f));
        return WASM_OK;
    case WASM_OP_F64_ABS:      out->d  = wasm_f64_abs(a.d); return WASM_OK;
    case WASM_OP_F64_NEG:      out->d  = wasm_bits_f64(wasm_f64_bits(a.d) ^ WASM_F64_SIGN_BIT); return WASM_OK;
    case WASM_OP_F64_CEIL:     out->d  = wasm_f64_ceil(a.d); return WASM_OK;
    case WASM_OP_F64_FLOOR:    out->d  = wasm_f64_floor(a.d); return WASM_OK;
    case WASM_OP_F64_TRUNC:    out->d  = wasm_f64_trunc(a.d); return WASM_OK;
    case WASM_OP_F64_NEAREST:  out->d  = wasm_f64_nearest(a.d); return WASM_OK;
    case WASM_OP_F64_SQRT:     out->d  = wasm_f64_sqrt(a.d); return WASM_OK;
    case WASM_OP_I32_WRAP_I64:     out->u  = (u32)a.ul; return WASM_OK;
    case WASM_OP_I64_EXTEND_I32_S: out->l  = (i64)a.i; return WASM_OK;
    case WASM_OP_I64_EXTEND_I32_U: out->ul = (u64)a.u; return WASM_OK;
    case WASM_OP_I32_TRUNC_F32_S:
        if (a.f != a.f || a.f < WASM_F32_I32_MIN || a.f >= WASM_F32_I32_MAX) return WASM_ERR_INT_OVERFLOW;
        out->i = (i32)a.f;
        return WASM_OK;
    case WASM_OP_I32_TRUNC_F32_U:
        if (a.f != a.f || a.f <= -1.0f || a.f >= WASM_F32_U32_MAX) return WASM_ERR_INT_OVERFLOW;
        out->u = (u32)a.f;
        return WASM_OK;
    case WASM_OP_I32_TRUNC_F64_S:
        if (a.d != a.d || a.d <= WASM_F64_I32_MIN_EX || a.d >= WASM_F64_I32_MAX) return WASM_ERR_INT_OVERFLOW;
        out->i = (i32)a.d;
        return WASM_OK;
    case WASM_OP_I32_TRUNC_F64_U:
        if (a.d != a.d || a.d <= -1.0 || a.d >= WASM_F64_U32_MAX) return WASM_ERR_INT_OVERFLOW;
        out->u = (u32)a.d;
        return WASM_OK;
    case WASM_OP_I64_TRUNC_F32_S:
        if (a.f != a.f || a.f < WASM_F32_I64_MIN || a.f >= WASM_F32_I64_MAX) return WASM_ERR_INT_OVERFLOW;
        out->l = (i64)a.f;
        return WASM_OK;
    case WASM_OP_I64_TRUNC_F32_U:
        if (a.f != a.f || a.f <= -1.0f || a.f >= WASM_F32_U64_MAX) return WASM_ERR_INT_OVERFLOW;
        out->ul = (u64)a.f;
        return WASM_OK;
    case WASM_OP_I64_TRUNC_F64_S:
        if (a.d != a.d || a.d < WASM_F64_I64_MIN || a.d >= WASM_F64_I64_MAX) return WASM_ERR_INT_OVERFLOW;
        out->l = (i64)a.d;
        return WASM_OK;
    case WASM_OP_I64_TRUNC_F64_U:
        if (a.d != a.d || a.d <= -1.0 || a.d >= WASM_F64_U64_MAX) return WASM_ERR_INT_OVERFLOW;
        out->ul = (u64)a.d;
        return WASM_OK;
    case WASM_OP_F32_CVT_I32_S:   out->f  = (f32)a.i; return WASM_OK;
    case WASM_OP_F32_CVT_I32_U:   out->f  = (f32)a.u; return WASM_OK;
    case WASM_OP_F32_CVT_I64_S:   out->f  = (f32)a.l; return WASM_OK;
    case WASM_OP_F32_CVT_I64_U:   out->f  = (f32)a.ul; return WASM_OK;
    case WASM_OP_F32_DEMOTE_F64:  out->f  = (f32)a.d; return WASM_OK;
    case WASM_OP_F64_CVT_I32_S:   out->d  = (f64)a.i; return WASM_OK;
    case WASM_OP_F64_CVT_I32_U:   out->d  = (f64)a.u; return WASM_OK;
    case WASM_OP_F64_CVT_I64_S:   out->d  = (f64)a.l; return WASM_OK;
    case WASM_OP_F64_CVT_I64_U:   out->d  = (f64)a.ul; return WASM_OK;
    case WASM_OP_F64_PROMOTE_F32: out->d  = (f64)a.f; return WASM_OK;
    case WASM_OP_I32_REINT_F32:   out->u  = wasm_f32_bits(a.f); return WASM_OK;
    case WASM_OP_I64_REINT_F64:   out->ul = wasm_f64_bits(a.d); return WASM_OK;
    case WASM_OP_F32_REINT_I32:   out->f  = wasm_bits_f32(a.u); return WASM_OK;
    case WASM_OP_F64_REINT_I64:   out->d  = wasm_bits_f64(a.ul); return WASM_OK;
    case WASM_OP_I32_EXT8_S:      out->i  = (i32)(i8)a.i; return WASM_OK;
    case WASM_OP_I32_EXT16_S:     out->i  = (i32)(i16)a.i; return WASM_OK;
    case WASM_OP_I64_EXT8_S:      out->l  = (i64)(i8)a.l; return WASM_OK;
    case WASM_OP_I64_EXT16_S:     out->l  = (i64)(i16)a.l; return WASM_OK;
    case WASM_OP_I64_EXT32_S:     out->l  = (i64)(i32)a.l; return WASM_OK;
    default: return WASM_ERR_TRAP;
    }
}

/* ---- Call Frame, Branch & Return Helpers ---- */

static inline WasmErr wasm_call_setup(WasmVm *vm, WasmState *st, u32 target_fn, u32 ret_pc,
                                      i32 trap_fn, u32 trap_pc, u32 *out_pc) {
    const WasmFunc *fn = &st->funcs[target_fn];
    const WasmFuncType *ft = &st->types[fn->type_idx];
    u32 pcnt = ft->param_cnt;
    u32 rcnt = ft->ret_cnt;
    u32 base_val = (st->call_sp > 0u) ? st->call_stack[st->call_sp - 1u].val_base : 0u;
    if (st->val_sp < base_val + pcnt) return wasm_trap(vm, WASM_ERR_TRAP, trap_fn, trap_pc, "call underflow");

    if (fn->is_import) {
        if (!fn->host_fn) return wasm_trap(vm, WASM_ERR_MISSING_IMPORT, trap_fn, trap_pc, "unbound host import");
        u32 arg_base = st->val_sp - pcnt;
        if (pcnt > 0u) mem_copy(st->host_args, st->val_stack + arg_base, pcnt * sizeof(WasmVal));
        st->val_sp = arg_base;
        if (rcnt > 0u) mem_zero(st->host_rets, rcnt * sizeof(WasmVal));
        WasmErr he = fn->host_fn(vm, fn->host_ctx, st->host_args, (i32)pcnt, st->host_rets, (i32)rcnt);
        if (he != WASM_OK) {
            if (vm->last_err == WASM_OK) wasm_trap(vm, he, trap_fn, trap_pc, wasm_err_str(he));
            return he;
        }
        if (st->val_sp + rcnt > WASM_VAL_STACK_CAP) return wasm_trap(vm, WASM_ERR_STACK_OVERFLOW, trap_fn, trap_pc, "stack overflow");
        if (rcnt > 0u) {
            mem_copy(st->val_stack + st->val_sp, st->host_rets, rcnt * sizeof(WasmVal));
            st->val_sp += rcnt;
        }
        *out_pc = ret_pc;
        return WASM_OK;
    }

    if (st->call_sp >= WASM_CALL_STACK_CAP) return wasm_trap(vm, WASM_ERR_CALL_DEPTH, trap_fn, trap_pc, "call depth exceeded");
    if (st->ctrl_sp >= WASM_CTRL_STACK_CAP) return wasm_trap(vm, WASM_ERR_STACK_OVERFLOW, trap_fn, trap_pc, "ctrl overflow");
    if (st->val_sp + fn->local_cnt > WASM_VAL_STACK_CAP) return wasm_trap(vm, WASM_ERR_STACK_OVERFLOW, trap_fn, trap_pc, "stack overflow");

    u32 local_base = st->val_sp - pcnt;
    if (fn->local_cnt > 0u) {
        mem_zero(st->val_stack + st->val_sp, fn->local_cnt * sizeof(WasmVal));
        st->val_sp += fn->local_cnt;
    }
    WasmCallFrame *cf = &st->call_stack[st->call_sp++];
    cf->func_idx   = (i32)target_fn;
    cf->ret_pc     = ret_pc;
    cf->local_base = local_base;
    cf->val_base   = st->val_sp;
    cf->ctrl_base  = st->ctrl_sp;
    cf->ret_cnt    = rcnt;

    WasmCtrlFrame *tf = &st->ctrl_stack[st->ctrl_sp++];
    tf->kind    = WASM_CTRL_FUNC;
    tf->arity   = (u8)rcnt;
    tf->val_sp  = cf->val_base;
    tf->cont_pc = fn->code_off + fn->code_len;
    tf->end_pc  = fn->code_off + fn->code_len - 1u;
    *out_pc     = fn->code_off;
    return WASM_OK;
}

static inline WasmErr wasm_do_return(WasmVm *vm, WasmState *st, u32 base_call_sp,
                                     u32 *pc, b32 *done) {
    WasmCallFrame cf = st->call_stack[--st->call_sp];
    u32 rc = cf.ret_cnt;
    if (st->val_sp < cf.val_base + rc) return wasm_trap(vm, WASM_ERR_TRAP, cf.func_idx, *pc, "return underflow");
    if (rc > 0u) mem_move(st->val_stack + cf.local_base, st->val_stack + (st->val_sp - rc), rc * sizeof(WasmVal));
    st->val_sp  = cf.local_base + rc;
    st->ctrl_sp = cf.ctrl_base;
    if (st->call_sp == base_call_sp) {
        *done = 1;
        return WASM_OK;
    }
    *pc = cf.ret_pc;
    return WASM_OK;
}

static inline WasmErr wasm_do_branch(WasmVm *vm, WasmState *st, u32 base_call_sp,
                                     u32 depth, i32 cur_fn, u32 inst_pc, u32 *pc, b32 *done) {
    const WasmCallFrame *cf = &st->call_stack[st->call_sp - 1u];
    if (depth >= st->ctrl_sp - cf->ctrl_base) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "bad branch depth");
    u32 tidx = st->ctrl_sp - 1u - depth;
    WasmCtrlFrame tf = st->ctrl_stack[tidx];
    if (tf.kind == WASM_CTRL_FUNC) return wasm_do_return(vm, st, base_call_sp, pc, done);
    if (tf.kind == WASM_CTRL_LOOP) {
        if (st->val_sp < tf.val_sp) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "loop br underflow");
        st->val_sp  = tf.val_sp;
        st->ctrl_sp = tidx + 1u;
        *pc         = tf.cont_pc;
        return WASM_OK;
    }
    u32 ar = tf.arity;
    if (st->val_sp < tf.val_sp + ar) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "br underflow");
    if (ar > 0u && st->val_sp != tf.val_sp + ar) st->val_stack[tf.val_sp] = st->val_stack[st->val_sp - 1u];
    st->val_sp  = tf.val_sp + ar;
    st->ctrl_sp = tidx;
    *pc         = tf.end_pc + 1u;
    return WASM_OK;
}

/* ---- Main Fuel-Metered Bytecode Interpreter Loop ---- */

static inline WasmErr wasm_exec_loop(WasmVm *vm, WasmState *st, u32 base_call_sp, u32 pc) {
    const u8 *code = st->mod_bytes;
    u32 mod_len = st->mod_len;
    WasmVal *vs = st->val_stack;

    for (;;) {
        const WasmCallFrame *cf = &st->call_stack[st->call_sp - 1u];
        i32 cur_fn = cf->func_idx;
        u32 vbase = cf->val_base;
        u32 inst_pc = pc;

        if (vm->fuel == 0u) return wasm_trap(vm, WASM_ERR_OUT_OF_FUEL, cur_fn, inst_pc, "out of fuel");
        vm->fuel--;
        vm->fuel_used++;

        if (pc >= mod_len) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "pc out of bounds");
        u8 op = code[pc++];
        WasmReader ir = { code, pc, mod_len };

        if (op == WASM_OP_NOP) continue;
        if (op == WASM_OP_UNREACHABLE) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "unreachable");

        if (op == WASM_OP_I32_CONST || op == WASM_OP_I64_CONST ||
            op == WASM_OP_F32_CONST || op == WASM_OP_F64_CONST) {
            if (st->val_sp >= WASM_VAL_STACK_CAP) return wasm_trap(vm, WASM_ERR_STACK_OVERFLOW, cur_fn, inst_pc, "stack overflow");
            WasmVal v;
            v.ul = 0u;
            if (op == WASM_OP_I32_CONST) {
                wasm_read_sleb32(&ir, &v.i);
            } else if (op == WASM_OP_I64_CONST) {
                wasm_read_sleb64(&ir, &v.l);
            } else if (op == WASM_OP_F32_CONST) {
                mem_copy(&v.f, code + ir.pos, sizeof(f32));
                ir.pos += (u32)sizeof(f32);
            } else {
                mem_copy(&v.d, code + ir.pos, sizeof(f64));
                ir.pos += (u32)sizeof(f64);
            }
            vs[st->val_sp++] = v;
            pc = ir.pos;
            continue;
        }

        if (op == WASM_OP_LOCAL_GET || op == WASM_OP_GLOBAL_GET) {
            u32 idx = 0u;
            wasm_read_uleb32(&ir, &idx);
            if (st->val_sp >= WASM_VAL_STACK_CAP) return wasm_trap(vm, WASM_ERR_STACK_OVERFLOW, cur_fn, inst_pc, "stack overflow");
            vs[st->val_sp++] = (op == WASM_OP_LOCAL_GET) ? vs[cf->local_base + idx] : st->globals[idx].val;
            pc = ir.pos;
            continue;
        }
        if (op == WASM_OP_LOCAL_SET || op == WASM_OP_LOCAL_TEE || op == WASM_OP_GLOBAL_SET) {
            u32 idx = 0u;
            wasm_read_uleb32(&ir, &idx);
            if (st->val_sp <= vbase) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "stack underflow");
            WasmVal v = vs[st->val_sp - 1u];
            if (op != WASM_OP_LOCAL_TEE) st->val_sp--;
            if (op == WASM_OP_GLOBAL_SET) st->globals[idx].val = v;
            else vs[cf->local_base + idx] = v;
            pc = ir.pos;
            continue;
        }
        if (op == WASM_OP_DROP) {
            if (st->val_sp <= vbase) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "stack underflow");
            st->val_sp--;
            continue;
        }
        if (op == WASM_OP_SELECT) {
            if (st->val_sp < vbase + WASM_SELECT_ARITY) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "stack underflow");
            i32 cond = vs[--st->val_sp].i;
            WasmVal v2 = vs[--st->val_sp];
            if (cond == 0) vs[st->val_sp - 1u] = v2;
            continue;
        }

        if (op == WASM_OP_BLOCK || op == WASM_OP_LOOP || op == WASM_OP_IF) {
            pc++;
            const WasmCtrlEntry *ce = wasm_find_ctrl(st, &st->funcs[cur_fn], inst_pc);
            if (!ce) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "missing ctrl entry");
            if (op == WASM_OP_IF) {
                if (st->val_sp <= vbase) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "stack underflow");
                if (vs[--st->val_sp].i == 0) {
                    if (ce->else_pc == 0u) {
                        pc = ce->end_pc + 1u;
                        continue;
                    }
                    pc = ce->else_pc + 1u;
                }
            }
            if (st->ctrl_sp >= WASM_CTRL_STACK_CAP) return wasm_trap(vm, WASM_ERR_STACK_OVERFLOW, cur_fn, inst_pc, "ctrl overflow");
            WasmCtrlFrame *tf = &st->ctrl_stack[st->ctrl_sp++];
            tf->kind    = ce->kind;
            tf->arity   = ce->arity;
            tf->val_sp  = st->val_sp;
            tf->cont_pc = (ce->kind == WASM_CTRL_LOOP) ? pc : (ce->end_pc + 1u);
            tf->end_pc  = ce->end_pc;
            continue;
        }
        if (op == WASM_OP_ELSE || op == WASM_OP_END) {
            if (st->ctrl_sp <= cf->ctrl_base) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "ctrl underflow");
            WasmCtrlFrame tf = st->ctrl_stack[--st->ctrl_sp];
            if (op == WASM_OP_END && tf.kind == WASM_CTRL_FUNC) {
                b32 done = 0;
                WasmErr re = wasm_do_return(vm, st, base_call_sp, &pc, &done);
                if (re != WASM_OK || done) return re;
                continue;
            }
            u32 ar = tf.arity;
            if (st->val_sp < tf.val_sp + ar) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "end underflow");
            if (ar > 0u && st->val_sp != tf.val_sp + ar) vs[tf.val_sp] = vs[st->val_sp - 1u];
            st->val_sp = tf.val_sp + ar;
            if (op == WASM_OP_ELSE) pc = tf.end_pc + 1u;
            continue;
        }
        if (op == WASM_OP_BR || op == WASM_OP_BR_IF) {
            u32 depth = 0u;
            wasm_read_uleb32(&ir, &depth);
            pc = ir.pos;
            if (op == WASM_OP_BR_IF) {
                if (st->val_sp <= vbase) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "stack underflow");
                if (vs[--st->val_sp].i == 0) continue;
            }
            b32 done = 0;
            WasmErr be = wasm_do_branch(vm, st, base_call_sp, depth, cur_fn, inst_pc, &pc, &done);
            if (be != WASM_OK || done) return be;
            continue;
        }
        if (op == WASM_OP_BR_TABLE) {
            if (st->val_sp <= vbase) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "stack underflow");
            u32 idx = vs[--st->val_sp].u;
            u32 cnt = 0u;
            wasm_read_uleb32(&ir, &cnt);
            u32 chosen = 0u;
            for (u32 k = 0u; k <= cnt; ++k) {
                u32 lbl = 0u;
                wasm_read_uleb32(&ir, &lbl);
                if (k == idx || (idx >= cnt && k == cnt)) chosen = lbl;
            }
            b32 done = 0;
            WasmErr be = wasm_do_branch(vm, st, base_call_sp, chosen, cur_fn, inst_pc, &pc, &done);
            if (be != WASM_OK || done) return be;
            continue;
        }
        if (op == WASM_OP_RETURN) {
            b32 done = 0;
            WasmErr re = wasm_do_return(vm, st, base_call_sp, &pc, &done);
            if (re != WASM_OK || done) return re;
            continue;
        }
        if (op == WASM_OP_CALL || op == WASM_OP_CALL_INDIRECT) {
            u32 target = 0u;
            if (op == WASM_OP_CALL) {
                wasm_read_uleb32(&ir, &target);
            } else {
                u32 tidx = 0u;
                u8 resv = 0u;
                wasm_read_uleb32(&ir, &tidx);
                wasm_read_byte(&ir, &resv);
                if (st->val_sp <= vbase) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "stack underflow");
                u32 elem = vs[--st->val_sp].u;
                if (!st->has_table || elem >= st->table_size) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "call_indirect oob");
                i32 fn_id = st->table[elem];
                if (fn_id < 0 || !wasm_types_match(st, st->funcs[fn_id].type_idx, tidx)) {
                    return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "call_indirect mismatch");
                }
                target = (u32)fn_id;
            }
            WasmErr ce = wasm_call_setup(vm, st, target, ir.pos, cur_fn, inst_pc, &pc);
            if (ce != WASM_OK) return ce;
            continue;
        }

        if (op >= WASM_OP_I32_LOAD && op <= WASM_OP_I64_LOAD32_U) {
            u32 align = 0u;
            u32 off = 0u;
            wasm_read_uleb32(&ir, &align);
            wasm_read_uleb32(&ir, &off);
            pc = ir.pos;
            if (st->val_sp <= vbase) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "stack underflow");
            WasmVal out;
            WasmErr le = wasm_exec_load(vm, op, vs[st->val_sp - 1u].u, off, &out);
            if (le != WASM_OK) return wasm_trap(vm, le, cur_fn, inst_pc, wasm_err_str(le));
            vs[st->val_sp - 1u] = out;
            continue;
        }
        if (op >= WASM_OP_I32_STORE && op <= WASM_OP_I64_STORE32) {
            u32 align = 0u;
            u32 off = 0u;
            wasm_read_uleb32(&ir, &align);
            wasm_read_uleb32(&ir, &off);
            pc = ir.pos;
            if (st->val_sp < vbase + 2u) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "stack underflow");
            WasmVal val = vs[--st->val_sp];
            WasmErr se = wasm_exec_store(vm, op, vs[--st->val_sp].u, off, val);
            if (se != WASM_OK) return wasm_trap(vm, se, cur_fn, inst_pc, wasm_err_str(se));
            continue;
        }
        if (op == WASM_OP_MEM_SIZE || op == WASM_OP_MEM_GROW) {
            pc++;
            if (op == WASM_OP_MEM_SIZE) {
                if (st->val_sp >= WASM_VAL_STACK_CAP) return wasm_trap(vm, WASM_ERR_STACK_OVERFLOW, cur_fn, inst_pc, "stack overflow");
                WasmVal v;
                v.ul = 0u;
                v.u  = vm->mem_pages;
                vs[st->val_sp++] = v;
            } else {
                if (st->val_sp <= vbase) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "stack underflow");
                u32 delta = vs[st->val_sp - 1u].u;
                vs[st->val_sp - 1u].ul = 0u;
                vs[st->val_sp - 1u].i  = wasm_mem_grow(vm, st, delta);
            }
            continue;
        }

        if (op == WASM_OP_I32_EQZ || op == WASM_OP_I64_EQZ ||
            (op >= WASM_OP_I32_CLZ && op <= WASM_OP_I32_POPCNT) ||
            (op >= WASM_OP_I64_CLZ && op <= WASM_OP_I64_POPCNT) ||
            (op >= WASM_OP_F32_ABS && op <= WASM_OP_F32_SQRT) ||
            (op >= WASM_OP_F64_ABS && op <= WASM_OP_F64_SQRT) ||
            (op >= WASM_OP_I32_WRAP_I64 && op <= WASM_OP_I64_EXT32_S)) {
            if (st->val_sp <= vbase) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "stack underflow");
            WasmVal out;
            WasmErr ue = wasm_exec_unary(op, vs[st->val_sp - 1u], &out);
            if (ue != WASM_OK) return wasm_trap(vm, ue, cur_fn, inst_pc, wasm_err_str(ue));
            vs[st->val_sp - 1u] = out;
            continue;
        }

        if ((op >= WASM_OP_I32_EQ && op <= WASM_OP_I32_GE_U) ||
            (op >= WASM_OP_I64_EQ && op <= WASM_OP_F64_GE) ||
            (op >= WASM_OP_I32_ADD && op <= WASM_OP_I32_ROTR) ||
            (op >= WASM_OP_I64_ADD && op <= WASM_OP_I64_ROTR) ||
            (op >= WASM_OP_F32_ADD && op <= WASM_OP_F32_COPYSIGN) ||
            (op >= WASM_OP_F64_ADD && op <= WASM_OP_F64_COPYSIGN)) {
            if (st->val_sp < vbase + 2u) return wasm_trap(vm, WASM_ERR_TRAP, cur_fn, inst_pc, "stack underflow");
            WasmVal b = vs[--st->val_sp];
            WasmVal a = vs[st->val_sp - 1u];
            if (op <= WASM_OP_F64_GE) {
                vs[st->val_sp - 1u] = wasm_exec_cmp(op, a, b);
            } else {
                WasmVal out;
                WasmErr be = wasm_exec_bin(op, a, b, &out);
                if (be != WASM_OK) return wasm_trap(vm, be, cur_fn, inst_pc, wasm_err_str(be));
                vs[st->val_sp - 1u] = out;
            }
            continue;
        }

        return wasm_trap(vm, WASM_ERR_UNSUPPORTED, cur_fn, inst_pc, "unsupported opcode");
    }
}

/* ---- Public Exported Function Entry Point ---- */

static inline WasmErr wasm_vm_call(WasmVm *vm, i32 func_idx, u64 fuel_budget,
                                   const WasmVal *args, i32 argc,
                                   WasmVal *rets, i32 retc) {
    if (!vm || !vm->internal) return WASM_ERR_BAD_ARGS;
    WasmState *st = (WasmState *)vm->internal;
    if (func_idx < 0 || (u32)func_idx >= st->func_count) {
        return wasm_fail(vm, WASM_ERR_BAD_EXPORT, "invalid function index");
    }
    const WasmFunc *fn = &st->funcs[func_idx];
    const WasmFuncType *ft = &st->types[fn->type_idx];
    if (argc != (i32)ft->param_cnt || (argc > 0 && !args) ||
        retc != (i32)ft->ret_cnt || (retc > 0 && !rets)) {
        return wasm_fail(vm, WASM_ERR_BAD_ARGS, "argument or return count mismatch");
    }

    if (st->call_sp == 0u) {
        vm->fuel       = fuel_budget;
        vm->fuel_used  = 0u;
        vm->last_err   = WASM_OK;
        vm->trap_func  = IDX_NONE;
        vm->trap_pc    = 0u;
        vm->err_msg[0] = 0;
    }
    if (st->start_func >= 0 && !st->start_ran) {
        st->start_ran = 1;
        WasmErr se = wasm_vm_call(vm, st->start_func, vm->fuel, 0, 0, 0, 0);
        if (se != WASM_OK) return se;
    }
    if (fn->is_import) {
        if (vm->fuel == 0u) return wasm_trap(vm, WASM_ERR_OUT_OF_FUEL, func_idx, 0u, "out of fuel");
        vm->fuel--;
        vm->fuel_used++;
    }

    u32 saved_call_sp = st->call_sp;
    u32 saved_ctrl_sp = st->ctrl_sp;
    u32 saved_val_sp  = st->val_sp;
    if (st->val_sp + (u32)argc > WASM_VAL_STACK_CAP) {
        return wasm_trap(vm, WASM_ERR_STACK_OVERFLOW, func_idx, 0u, "stack overflow");
    }
    for (i32 i = 0; i < argc; ++i) st->val_stack[st->val_sp++] = args[i];

    u32 entry_pc = 0u;
    WasmErr err = wasm_call_setup(vm, st, (u32)func_idx, 0u, func_idx, 0u, &entry_pc);
    if (err == WASM_OK && !fn->is_import) err = wasm_exec_loop(vm, st, saved_call_sp, entry_pc);
    if (err == WASM_OK && retc > 0) mem_copy(rets, st->val_stack + saved_val_sp, (usize)retc * sizeof(WasmVal));
    st->call_sp = saved_call_sp;
    st->ctrl_sp = saved_ctrl_sp;
    st->val_sp  = saved_val_sp;
    return err;
}
