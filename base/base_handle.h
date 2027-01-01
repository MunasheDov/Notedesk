#pragma once

/*
 * base/base_handle.h — Freestanding C11 Distinct Typed Handles & Zero-Is-Empty Pools.
 *
 * Design Policy:
 *  - Every distinct index/reference address space uses its own single-field struct
 *    handle sized to the space's capacity (u8, u16, or u32) for compile-time type
 *    safety and tight RAM packing with zero runtime overhead.
 *  - Raw value 0 is ALWAYS the universal NIL / EMPTY / INVALID handle. Zero-initialized
 *    structs ({0}, mem_zero, os_mem_calloc) automatically start in valid empty state.
 *  - Slot-0-is-empty arrays materialize a zeroed empty sentinel at arr[0], storing real
 *    items at 1..count (requiring cap >= count + 1), so arr[h.v] is always safe to read
 *    even for NIL handles.
 *  - External 0-based serialization / IPC boundaries convert explicitly via
 *    <prefix>_from_idx0(i32) and <prefix>_to_idx0(Type).
 */

#define BASE_HANDLE_NIL(Type) ((Type){ 0 })

#define BASE_DEFINE_HANDLE(Type, prefix, Storage)                                         \
    typedef struct { Storage v; } Type;                                                   \
    BASE_STATIC_ASSERT(sizeof(Type) == sizeof(Storage), #Type " handle size mismatch");   \
    static inline Type    prefix##_nil(void)          { return (Type){ 0 }; }             \
    static inline Type    prefix##_make(Storage raw)  { return (Type){ raw }; }           \
    static inline b32     prefix##_is_nil(Type h)     { return h.v == 0; }                \
    static inline b32     prefix##_is_valid(Type h)   { return h.v != 0; }                \
    static inline b32     prefix##_eq(Type a, Type b) { return a.v == b.v; }              \
    static inline Storage prefix##_raw(Type h)        { return h.v; }                     \
    static inline Type    prefix##_from_idx0(i32 idx0) {                                  \
        return idx0 >= 0 ? (Type){ (Storage)(idx0 + 1) } : (Type){ 0 };                   \
    }                                                                                     \
    static inline i32     prefix##_to_idx0(Type h) {                                      \
        return h.v != 0 ? (i32)h.v - 1 : IDX_NONE;                                        \
    }

/* Slot-0-is-empty pool helpers (real elements occupy indices 1..count, arr[0] is empty). */
#define BASE_HANDLE_VALID_IN(h, count) ((h).v != 0 && (usize)(h).v <= (usize)(count))
#define BASE_HANDLE_AT(arr, h, count)  ((arr)[BASE_HANDLE_VALID_IN((h), (count)) ? (h).v : 0])
#define BASE_HANDLE_PTR(arr, h, count) (&(arr)[BASE_HANDLE_VALID_IN((h), (count)) ? (h).v : 0])
