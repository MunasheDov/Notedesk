#pragma once

/*
 * Freestanding LRU cache for bilinearly scaled XRGB (0xAARRGGBB) images (Pure C11).
 * Zero OS/libc headers; caller owns the ImgScaleCache instance and frees it via
 * img_scale_cache_shutdown() (zero globals, zero leaks, re-entrant).
 */

#include "base_os.h"

enum {
    IMG_CACHE_CAP        = 64,
    IMG_CACHE_MAX_BYTES  = 16u * 1024u * 1024u,
    IMG_CACHE_MIN_PX     = 1024,
    IMG_CACHE_MAX_PX     = 1280 * 1024,
    IMG_CACHE_SIG_HALF   = 2,
    IMG_CACHE_SIG_THIRD  = 3,
    IMG_CACHE_SIG_QTR    = 4,
    IMG_CACHE_SIG_TWO    = 2,
    IMG_CACHE_SIG_THREE  = 3,
    IMG_CACHE_SIG_SHIFT  = 32,
};

#define IMG_CACHE_FNV_OFFSET 14695981039346656037ULL
#define IMG_CACHE_FNV_PRIME  1099511628211ULL

typedef struct {
    const u32 *src;
    i32        sw;
    i32        sh;
    i32        dw;
    i32        dh;
    u64        sig;
    u64        last_use;
    u32       *pixels;
    usize      bytes;
    b32        valid;
} ImgScaleCacheEntry;

typedef struct ImgScaleCache {
    ImgScaleCacheEntry entries[IMG_CACHE_CAP];
    usize              used_bytes;
    u64                clock;
} ImgScaleCache;

static inline u64 img_scale_cache_mix(u64 h, u32 v) {
    h ^= (u64)v;
    h *= IMG_CACHE_FNV_PRIME;
    return h;
}

static inline u64 img_scale_cache_sig(const u32 *src, i32 sw, i32 sh) {
    usize w = (usize)sw;
    usize h = (usize)sh;
    u64 hval = IMG_CACHE_FNV_OFFSET;
    hval = img_scale_cache_mix(hval, src[0]);
    hval = img_scale_cache_mix(hval, src[(h / IMG_CACHE_SIG_THIRD) * w + (w / IMG_CACHE_SIG_THIRD)]);
    hval = img_scale_cache_mix(hval, src[(h / IMG_CACHE_SIG_QTR) * w + (w / IMG_CACHE_SIG_HALF)]);
    hval = img_scale_cache_mix(hval, src[(h / IMG_CACHE_SIG_HALF) * w + (w / IMG_CACHE_SIG_HALF)]);
    hval = img_scale_cache_mix(hval, src[((h * IMG_CACHE_SIG_THREE) / IMG_CACHE_SIG_QTR) * w + (w / IMG_CACHE_SIG_QTR)]);
    hval = img_scale_cache_mix(hval, src[((h * IMG_CACHE_SIG_TWO) / IMG_CACHE_SIG_THIRD) * w + ((w * IMG_CACHE_SIG_TWO) / IMG_CACHE_SIG_THIRD)]);
    hval = img_scale_cache_mix(hval, src[w * h - 1u]);
    return hval ^ (hval >> IMG_CACHE_SIG_SHIFT);
}

static inline b32 img_scale_cache_eligible(i32 sw, i32 sh, i32 dw, i32 dh) {
    if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return 0;
    if (sw == dw && sh == dh) return 0;
    i64 px = (i64)dw * (i64)dh;
    return px >= (i64)IMG_CACHE_MIN_PX && px <= (i64)IMG_CACHE_MAX_PX;
}

static inline void img_scale_cache_evict_slot(ImgScaleCache *cache, i32 idx) {
    ImgScaleCacheEntry *e = &cache->entries[idx];
    if (!e->valid) return;
    if (e->pixels) os_mem_free(e->pixels);
    if (cache->used_bytes >= e->bytes) cache->used_bytes -= e->bytes;
    else cache->used_bytes = 0;
    e->pixels = 0;
    e->bytes = 0;
    e->valid = 0;
}

static inline i32 img_scale_cache_find_lru(const ImgScaleCache *cache) {
    i32 best = -1;
    u64 best_use = 0;
    for (i32 i = 0; i < IMG_CACHE_CAP; ++i) {
        if (!cache->entries[i].valid) continue;
        if (best < 0 || cache->entries[i].last_use < best_use) {
            best = i;
            best_use = cache->entries[i].last_use;
        }
    }
    return best;
}

static inline const u32 *img_scale_cache_lookup(ImgScaleCache *cache, const u32 *src,
                                                i32 sw, i32 sh, i32 dw, i32 dh, u64 *out_sig) {
    if (!cache || !src || !img_scale_cache_eligible(sw, sh, dw, dh)) return 0;
    u64 sig = img_scale_cache_sig(src, sw, sh);
    if (out_sig) *out_sig = sig;
    for (i32 i = 0; i < IMG_CACHE_CAP; ++i) {
        ImgScaleCacheEntry *e = &cache->entries[i];
        if (!e->valid || !e->pixels) continue;
        if (e->src == src && e->sw == sw && e->sh == sh &&
            e->dw == dw && e->dh == dh && e->sig == sig) {
            e->last_use = ++cache->clock;
            return e->pixels;
        }
    }
    return 0;
}

static inline u32 *img_scale_cache_begin_insert(ImgScaleCache *cache, const u32 *src,
                                                i32 sw, i32 sh, i32 dw, i32 dh, u64 sig) {
    if (!cache || !src || !img_scale_cache_eligible(sw, sh, dw, dh)) return 0;
    usize bytes = (usize)dw * (usize)dh * sizeof(u32);
    if (bytes == 0 || bytes > (usize)IMG_CACHE_MAX_BYTES) return 0;

    while (cache->used_bytes + bytes > (usize)IMG_CACHE_MAX_BYTES) {
        i32 lru = img_scale_cache_find_lru(cache);
        if (lru < 0) break;
        img_scale_cache_evict_slot(cache, lru);
    }

    i32 slot = -1;
    for (i32 i = 0; i < IMG_CACHE_CAP; ++i) {
        if (!cache->entries[i].valid) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        slot = img_scale_cache_find_lru(cache);
        if (slot < 0) return 0;
        img_scale_cache_evict_slot(cache, slot);
    }

    u32 *buf = (u32 *)os_mem_alloc(bytes);
    if (!buf) return 0;

    ImgScaleCacheEntry *e = &cache->entries[slot];
    e->src = src;
    e->sw = sw;
    e->sh = sh;
    e->dw = dw;
    e->dh = dh;
    e->sig = sig;
    e->last_use = ++cache->clock;
    e->pixels = buf;
    e->bytes = bytes;
    e->valid = 1;
    cache->used_bytes += bytes;
    return buf;
}

static inline void img_scale_cache_shutdown(ImgScaleCache *cache) {
    if (!cache) return;
    for (i32 i = 0; i < IMG_CACHE_CAP; ++i) {
        img_scale_cache_evict_slot(cache, i);
    }
    cache->used_bytes = 0;
    cache->clock = 0;
}
