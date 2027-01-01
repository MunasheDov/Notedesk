#pragma once

/*
 * os_font_atlas.h — Shared Freestanding Glyph Slab Allocator, Lazy Subpixel ASCII Page,
 *                   Per-Face Sparse Kerning/Advance Metrics & Text Width Measurement.
 */

#include "base/base_os.h"

enum {
    OS_FONT_GLYPH_INIT_CAP  = 1024,  /* Lazy initial non-ASCII hash table capacity (power of 2) */
    OS_FONT_GLYPH_MAX_CAP   = 8192,  /* Max non-ASCII hash table capacity before clean recycle */
    OS_FONT_LOAD_NUM        = 3,
    OS_FONT_LOAD_DEN        = 4,
    OS_FONT_SLAB_BYTES      = 16384, /* Compact 16 KiB slabs (up to 1 MiB/bucket, lazily allocated) */
    OS_FONT_MAX_SLABS       = 64,
    OS_FONT_SLAB_HEADROOM   = 4096,  /* Recycle before running dry on a large glyph */
    OS_FONT_GLYPH_MAX_DIM   = 256,
    OS_FONT_ASCII_LAST      = 126,
    OS_FONT_TAB_SPACES      = 4,
    OS_FONT_HASH_MULT       = 2654435761u,
    OS_FONT_KEY_PHASE_SHIFT = 2,
    OS_FONT_KERN_PAIR_CAP   = 2048,
    OS_FONT_SCALE_HALF_DIV  = 2,
};

typedef struct {
    i32 units_per_em;
    u16 adv_funits[OS_ASCII_GLYPH_CAP];
    u8  kern_left[OS_FONT_KERN_PAIR_CAP];
    u8  kern_right[OS_FONT_KERN_PAIR_CAP];
    i16 kern_funits[OS_FONT_KERN_PAIR_CAP];
    i32 kern_count;
    b32 ready;
} OS_FaceAsciiMetrics;

typedef struct {
    u32  codepoint;
    u8  *alpha;
    i16  w;
    i16  h;
    i16  left;
    i16  top;
    i16  advance;
    i16  adv_26_6;
    u8   phase;
    u8   format;
    u8   valid;
} OS_GlyphSlot;

typedef struct {
    u8           *slabs[OS_FONT_MAX_SLABS];
    i32           slab_idx;
    u32           slab_used;
    OS_GlyphSlot *slots;
    u32           slot_cap;
    u32           slot_count;
    OS_FontPage   page;
    b32           page_ready;
    b32           kern_ready;
} OS_FontAtlas;

static inline void os_font_atlas_reset(OS_FontAtlas *a) {
    for (i32 si = 1; si < OS_FONT_MAX_SLABS; ++si) {
        if (a->slabs[si]) {
            os_mem_free(a->slabs[si]);
            a->slabs[si] = 0;
        }
    }
    a->slab_idx   = 0;
    a->slab_used  = 0u;
    a->page_ready = 0;
    a->kern_ready = 0;
    a->slot_count = 0u;
    if (a->slots && a->slot_cap > 0u) {
        mem_zero(a->slots, (usize)a->slot_cap * sizeof(OS_GlyphSlot));
    }
    mem_zero(a->page.ascii_kern_26_6, sizeof(a->page.ascii_kern_26_6));
    mem_zero(a->page.ascii_subpx_ready, sizeof(a->page.ascii_subpx_ready));
}

static inline void os_font_atlas_free(OS_FontAtlas *a) {
    for (i32 si = 0; si < OS_FONT_MAX_SLABS; ++si) {
        if (a->slabs[si]) {
            os_mem_free(a->slabs[si]);
            a->slabs[si] = 0;
        }
    }
    if (a->slots) {
        os_mem_free(a->slots);
        a->slots = 0;
    }
    a->slot_cap   = 0u;
    a->slot_count = 0u;
    a->slab_idx   = 0;
    a->slab_used  = 0u;
    a->page_ready = 0;
    a->kern_ready = 0;
}

static inline void os_font_atlas_mem_stats(const OS_FontAtlas *a, u64 struct_bytes,
                                           u64 *out_cap, u64 *out_used) {
    u64 cap = struct_bytes;
    u64 used = struct_bytes;
    if (a) {
        if (a->slots && a->slot_cap > 0u) {
            u64 tbytes = (u64)a->slot_cap * (u64)sizeof(OS_GlyphSlot);
            cap += tbytes;
            used += (u64)a->slot_count * (u64)sizeof(OS_GlyphSlot);
        }
        for (i32 si = 0; si < OS_FONT_MAX_SLABS; ++si) {
            if (!a->slabs[si]) continue;
            cap += (u64)OS_FONT_SLAB_BYTES;
            if (si < a->slab_idx) used += (u64)OS_FONT_SLAB_BYTES;
            else if (si == a->slab_idx) used += (u64)a->slab_used;
        }
    }
    if (out_cap) *out_cap = cap;
    if (out_used) *out_used = used;
}

static inline u8 *os_font_atlas_alloc_glyph(OS_FontAtlas *a, u32 need) {
    if (need == 0u || need > OS_FONT_SLAB_BYTES) return 0;
    if (a->slab_used + need > OS_FONT_SLAB_BYTES && a->slab_idx + 1 < OS_FONT_MAX_SLABS) {
        a->slab_idx++;
        a->slab_used = 0u;
    }
    if (!a->slabs[a->slab_idx]) {
        a->slabs[a->slab_idx] = (u8 *)os_mem_alloc(OS_FONT_SLAB_BYTES);
    }
    u8 *slab = a->slabs[a->slab_idx];
    if (!slab || a->slab_used + need > OS_FONT_SLAB_BYTES) return 0;
    u8 *dst = slab + a->slab_used;
    a->slab_used += need;
    return dst;
}

static inline void os_font_atlas_recycle_glyphs(OS_FontAtlas *a) {
    a->slab_idx = 0;
    a->slab_used = 0u;
    a->slot_count = 0u;
    if (a->slots && a->slot_cap > 0u) {
        mem_zero(a->slots, (usize)a->slot_cap * sizeof(OS_GlyphSlot));
    }
    mem_zero(a->page.ascii_subpx_ready, sizeof(a->page.ascii_subpx_ready));
}

static inline b32 os_font_atlas_grow_slots(OS_FontAtlas *a, u32 new_cap) {
    OS_GlyphSlot *ns = (OS_GlyphSlot *)os_mem_calloc((usize)new_cap, sizeof(OS_GlyphSlot));
    if (!ns) return 0;
    u32 nmask = new_cap - 1u;
    if (a->slots && a->slot_cap > 0u) {
        for (u32 i = 0u; i < a->slot_cap; ++i) {
            if (!a->slots[i].valid) continue;
            u32 key = (a->slots[i].codepoint << OS_FONT_KEY_PHASE_SHIFT) |
                      (u32)(a->slots[i].phase & OS_FONT_PHASE_MASK);
            u32 pos = (key * OS_FONT_HASH_MULT) & nmask;
            for (u32 probe = 0u; probe < new_cap; ++probe) {
                OS_GlyphSlot *dst = &ns[(pos + probe) & nmask];
                if (!dst->valid) {
                    *dst = a->slots[i];
                    break;
                }
            }
        }
        os_mem_free(a->slots);
    }
    a->slots = ns;
    a->slot_cap = new_cap;
    return 1;
}

static inline OS_GlyphSlot *os_font_atlas_lookup(OS_FontAtlas *a, u32 cp, u8 phase, b32 *out_hit) {
    u8 ph = phase & OS_FONT_PHASE_MASK;
    if (!a->slots || a->slot_cap == 0u) {
        if (!os_font_atlas_grow_slots(a, OS_FONT_GLYPH_INIT_CAP)) {
            *out_hit = 0;
            return 0;
        }
    }
    u32 mask = a->slot_cap - 1u;
    u32 key  = (cp << OS_FONT_KEY_PHASE_SHIFT) | (u32)ph;
    u32 slot = (key * OS_FONT_HASH_MULT) & mask;
    for (u32 probe = 0u; probe < a->slot_cap; ++probe) {
        OS_GlyphSlot *s = &a->slots[(slot + probe) & mask];
        if (s->valid && s->codepoint == cp && s->phase == ph) {
            *out_hit = 1;
            return s;
        }
        if (!s->valid) break;
    }

    b32 slabs_low = (a->slab_idx + 1 >= OS_FONT_MAX_SLABS &&
                     a->slab_used + OS_FONT_SLAB_HEADROOM > OS_FONT_SLAB_BYTES) ? 1 : 0;
    if (slabs_low) {
        os_font_atlas_recycle_glyphs(a);
    } else if (a->slot_count * OS_FONT_LOAD_DEN >= a->slot_cap * OS_FONT_LOAD_NUM) {
        if (a->slot_cap < OS_FONT_GLYPH_MAX_CAP) {
            if (!os_font_atlas_grow_slots(a, a->slot_cap * 2u)) os_font_atlas_recycle_glyphs(a);
        } else {
            os_font_atlas_recycle_glyphs(a);
        }
    }

    mask = a->slot_cap - 1u;
    slot = (key * OS_FONT_HASH_MULT) & mask;
    for (u32 probe = 0u; probe < a->slot_cap; ++probe) {
        OS_GlyphSlot *s = &a->slots[(slot + probe) & mask];
        if (!s->valid) {
            a->slot_count++;
            *out_hit = 0;
            return s;
        }
    }
    *out_hit = 0;
    return 0;
}

static inline OS_Glyph os_font_slot_to_glyph(const OS_GlyphSlot *s) {
    OS_Glyph g = { s->alpha, s->w, s->h, s->left, s->top, s->advance, s->adv_26_6, s->format };
    return g;
}

static inline i32 os_font_scale_funits_26_6(i32 funits, i32 upem, i32 px) {
    if (funits == 0 || upem <= 0 || px <= 0) return 0;
    i64 num = (i64)funits * (i64)px * (i64)OS_FONT_ADV_UNIT;
    i64 bias = (funits >= 0) ? (i64)(upem / OS_FONT_SCALE_HALF_DIV)
                             : -(i64)(upem / OS_FONT_SCALE_HALF_DIV);
    return (i32)((num + bias) / (i64)upem);
}

/* Populates page advances + kerning in ~1 us from per-face unscaled metrics (zero rasterization!). */
static inline void os_font_atlas_apply_face_metrics(OS_FontAtlas *a, const OS_FaceAsciiMetrics *fm, i32 px) {
    if (!a || !fm || !fm->ready || fm->units_per_em <= 0) return;
    i32 upem = fm->units_per_em;
    i32 fallback_adv = i32_max(1, px / OS_FONT_SCALE_HALF_DIV);
    for (i32 i = 0; i < OS_ASCII_GLYPH_CAP; ++i) {
        i32 a26 = (fm->adv_funits[i] > 0)
            ? os_font_scale_funits_26_6((i32)fm->adv_funits[i], upem, px)
            : (fallback_adv << OS_FONT_ADV_SHIFT);
        i32 adv = i32_max(1, (a26 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT);
        a->page.ascii_adv_26_6[i] = (i16)a26;
        a->page.ascii_adv[i]      = (i16)adv;
    }
    for (i32 k = 0; k < fm->kern_count; ++k) {
        i32 k26 = os_font_scale_funits_26_6((i32)fm->kern_funits[k], upem, px);
        a->page.ascii_kern_26_6[fm->kern_left[k]][fm->kern_right[k]] = (i16)k26;
    }
    a->kern_ready = 1;
    a->page_ready = 1;
}

static inline void os_font_atlas_store_ascii_glyph(OS_FontAtlas *a, u32 cp, u8 phase, OS_Glyph g) {
    if (!a || cp < ASCII_SPACE || cp > OS_FONT_ASCII_LAST) return;
    u32 idx = cp - ASCII_SPACE;
    u8 ph = phase & OS_FONT_PHASE_MASK;
    a->page.ascii_subpx[ph][idx]       = g;
    a->page.ascii_subpx_ready[ph][idx] = 1;
    if (ph == 0) {
        a->page.ascii_glyph[idx]    = g;
        a->page.ascii_adv[idx]      = (i16)g.advance;
        a->page.ascii_adv_26_6[idx] = (i16)g.adv_26_6;
    }
}

static const char kOsFontPrewarmChars[] =
    " etaoinsrhldcumfpgwybvkxjqzETAOINSRHLDCUMFPGWYBVKXJQZ0123456789.,:;/-()[]>'\"?!";

static inline b32 os_font_atlas_prewarm_step(OS_FontAtlas *a, OS_FontStyle style, i32 px, i32 max_glyphs) {
    if (!a || max_glyphs <= 0) return 0;
    i32 done = 0;
    for (const char *p = kOsFontPrewarmChars; *p; ++p) {
        u32 cp = (u32)(u8)*p;
        if (cp < ASCII_SPACE || cp > OS_FONT_ASCII_LAST) continue;
        u32 idx = cp - ASCII_SPACE;
        if (!a->page.ascii_subpx_ready[0][idx]) {
            (void)os_font_glyph_subpx(style, px, cp, 0);
            done++;
            if (done >= max_glyphs) return 1;
        }
    }
    return 0;
}

static inline i32 os_font_atlas_text_width(OS_FontStyle style, i32 px, Str text) {
    if (text.len <= 0 || !text.data) return 0;
    const OS_FontPage *pg = os_font_page(style, px);
    i32 sp_adv_26_6 = (pg && pg->ascii_adv_26_6[0] > 0)
        ? (i32)pg->ascii_adv_26_6[0]
        : (i32_max(OS_FONT_TAB_SPACES, os_font_glyph_subpx(style, px, ' ', 0).advance) << OS_FONT_ADV_SHIFT);
    i32 tab_w_26_6 = i32_max(OS_FONT_TAB_SPACES << OS_FONT_ADV_SHIFT, sp_adv_26_6) * OS_FONT_TAB_SPACES;
    i32 w_26_6 = 0;
    u32 prev_cp = 0;
    const u8 *p = text.data;
    const u8 *end = text.data + text.len;
    while (p < end) {
        u8 b0 = *p;
        if (pg && b0 >= ASCII_SPACE && b0 <= OS_FONT_ASCII_LAST) {
            u32 idx = (u32)(b0 - ASCII_SPACE);
            if (prev_cp >= ASCII_SPACE && prev_cp <= OS_FONT_ASCII_LAST) {
                w_26_6 += (i32)pg->ascii_kern_26_6[prev_cp - ASCII_SPACE][idx];
            } else if (prev_cp != 0u) {
                w_26_6 += os_font_kerning_26_6(style, px, prev_cp, (u32)b0);
            }
            w_26_6 += (i32)pg->ascii_adv_26_6[idx];
            prev_cp = (u32)b0;
            p++;
        } else {
            u32 cp = utf8_next(&p, end);
            if (cp == '\n' || cp == '\r') {
                prev_cp = 0;
                continue;
            }
            if (cp == '\t') {
                w_26_6 += tab_w_26_6;
                prev_cp = 0;
                continue;
            }
            if (prev_cp != 0u) {
                w_26_6 += os_font_kerning_26_6(style, px, prev_cp, cp);
            }
            OS_Glyph g = os_font_glyph_subpx(style, px, cp, 0);
            w_26_6 += (g.adv_26_6 > 0) ? g.adv_26_6 : (g.advance << OS_FONT_ADV_SHIFT);
            prev_cp = cp;
        }
    }
    return (w_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
}

static inline i32 os_font_name_cmp_nocase(const char *a, const char *b) {
    if (!a) a = "";
    if (!b) b = "";
    while (*a && *b) {
        u8 ca = ascii_lower((u8)*a);
        u8 cb = ascii_lower((u8)*b);
        if (ca != cb) return (i32)ca - (i32)cb;
        ++a;
        ++b;
    }
    return (i32)ascii_lower((u8)*a) - (i32)ascii_lower((u8)*b);
}

static inline void os_font_family_push_unique(OS_FontFamily *out, isize *count, isize max_count, const char *name) {
    if (!out || !count || !name || !name[0] || *count >= max_count) return;
    Str s = str_trim(str_from_cstr(name));
    if (s.len <= 0) return;
    for (isize i = 0; i < *count; ++i) {
        if (str_eq_nocase(str_from_cstr(out[i].name), s)) return;
    }
    cstr_copy(out[*count].name, (isize)OS_FONT_NAME_CAP, s);
    (*count)++;
}

static inline void os_font_family_sort_range(OS_FontFamily *list, isize start, isize count) {
    for (isize i = start + 1; i < count; ++i) {
        OS_FontFamily key = list[i];
        isize j = i - 1;
        while (j >= start && os_font_name_cmp_nocase(list[j].name, key.name) > 0) {
            list[j + 1] = list[j];
            --j;
        }
        list[j + 1] = key;
    }
}
