#pragma once

/*
 * GENERATED FILE — DO NOT EDIT DIRECTLY.
 * Source: app/containers.def (regenerated automatically by ./nob via tools/gen_containers.c)
 */

#include "base/base.h"

#include "base/base_str.h"
/* ---- Slice: StrSlice (Str) ---- */
typedef struct {
    Str *data;
    isize len;
    isize cap;
} StrSlice;

static inline StrSlice str_slice_arr_view(Str *data, isize len) {
    StrSlice s = { data, len, len };
    return s;
}

static inline Str *str_slice_arr_at(StrSlice s, isize i) {
    BASE_ASSERT(i >= 0 && i < s.len);
    return &s.data[i];
}

static inline Str *str_slice_arr_push(Arena *a, StrSlice *s) {
    if (s->len >= s->cap) {
        isize ncap = s->cap > 0 ? s->cap * 2 : 16;
        if (s->data && (u8 *)(s->data + s->cap) == a->beg) {
            arena_push(a, Str, ncap - s->cap);
            s->cap = ncap;
        } else {
            Str *nd = arena_push(a, Str, ncap);
            if (s->len > 0) mem_copy(nd, s->data, (usize)(s->len * (isize)sizeof(Str)));
            s->data = nd;
            s->cap = ncap;
        }
    }
    Str *slot = &s->data[s->len++];
    mem_zero(slot, sizeof(Str));
    return slot;
}

static inline void str_slice_arr_append(Arena *a, StrSlice *s, Str val) {
    *str_slice_arr_push(a, s) = val;
}

