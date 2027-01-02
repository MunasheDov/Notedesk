#pragma once

/*
 * base_ole2.h — Freestanding Pure-C11 MS-CFB (OLE2 Compound File Binary) Container Reader.
 *
 * Supports v3 (512-byte sectors) and v4 (4096-byte sectors), DIFAT + FAT + Mini-FAT + Root
 * mini-stream + UTF-16LE directory entries. Every FAT, Mini-FAT, and DIFAT chain walk enforces
 * visited-sector bitset cycle detection so malformed OLE2 files can never infinite-loop.
 * Zero libc, zero OS headers, zero app-domain refs, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_str.h"

enum {
    OLE2_HDR_SIZE           = 512,
    OLE2_SIG_LEN            = 8,
    OLE2_VER_3              = 3,
    OLE2_VER_4              = 4,
    OLE2_BYTE_ORDER_LE      = 0xFFFEu,
    OLE2_V3_SEC_SHIFT       = 9,
    OLE2_V4_SEC_SHIFT       = 12,
    OLE2_HDR_MAJ_VER_OFF    = 26,
    OLE2_HDR_BYTE_ORD_OFF   = 28,
    OLE2_HDR_SEC_SHIFT_OFF  = 30,
    OLE2_HDR_MINI_SHIFT_OFF = 32,
    OLE2_HDR_NUM_FAT_OFF    = 44,
    OLE2_HDR_FIRST_DIR_OFF  = 48,
    OLE2_HDR_MINI_CUT_OFF   = 56,
    OLE2_HDR_FIRST_MFAT_OFF = 60,
    OLE2_HDR_NUM_MFAT_OFF   = 64,
    OLE2_HDR_FIRST_DIF_OFF  = 68,
    OLE2_HDR_NUM_DIF_OFF    = 72,
    OLE2_HDR_DIFAT_OFF      = 76,
    OLE2_HDR_DIFAT_COUNT    = 109,
    OLE2_DIR_ENTRY_SIZE     = 128,
    OLE2_DIR_NAME_MAX_BYTES = 64,
    OLE2_DIR_NAME_LEN_OFF   = 64,
    OLE2_DIR_OBJ_TYPE_OFF   = 66,
    OLE2_DIR_LEFT_SIB_OFF   = 68,
    OLE2_DIR_RIGHT_SIB_OFF  = 72,
    OLE2_DIR_CHILD_OFF      = 76,
    OLE2_DIR_START_SEC_OFF  = 116,
    OLE2_DIR_SIZE_OFF       = 120,
    OLE2_OBJ_EMPTY          = 0,
    OLE2_OBJ_STORAGE        = 1,
    OLE2_OBJ_STREAM         = 2,
    OLE2_OBJ_ROOT           = 5,
    OLE2_U32_BYTES          = 4,
    OLE2_BYTE_2             = 2,
    OLE2_BYTE_3             = 3,
    OLE2_SHIFT_8            = 8,
    OLE2_SHIFT_16           = 16,
    OLE2_SHIFT_24           = 24,
    OLE2_SHIFT_32           = 32,
    OLE2_BIT_SHIFT          = 3,
    OLE2_BIT_MASK           = 7,
    OLE2_UTF16_HI_LO        = 0xD800u,
    OLE2_UTF16_HI_HI        = 0xDBFFu,
    OLE2_UTF16_LO_LO        = 0xDC00u,
    OLE2_UTF16_LO_HI        = 0xDFFFu,
    OLE2_UTF16_SURR_SHIFT   = 10,
    OLE2_UTF16_SURR_BASE    = 0x10000u,
    OLE2_UTF16_SURR_MASK    = 0x3FFu,
    OLE2_UTF8_MAX_NAME      = 128,
};

static const u32 OLE2_MAXREGSECT = 0xFFFFFFFAu;
static const u32 OLE2_ENDOFCHAIN = 0xFFFFFFFEu;
static const u32 OLE2_FREESECT   = 0xFFFFFFFFu;

typedef struct {
    Str name;
    u8  obj_type;
    u32 start_sec;
    u64 size;
    i32 left_sib;
    i32 right_sib;
    i32 child;
} Ole2Entry;

typedef struct {
    const u8  *data;
    isize      len;
    u16        major_ver;
    u32        sector_shift;
    u32        sector_size;
    u32        mini_sector_shift;
    u32        mini_sector_size;
    u32        mini_cutoff;
    u32        total_sectors;
    u32       *fat;
    i32        fat_count;
    u32       *minifat;
    i32        minifat_count;
    u32       *mini_stream_secs;
    i32        mini_stream_sec_count;
    u64        mini_stream_size;
    Ole2Entry *entries;
    i32        entry_count;
} Ole2File;

/* ---- Low-Level Helpers ---- */

static inline u16 ole2_rd16(const u8 *p) {
    return (u16)((u32)p[0] | ((u32)p[1] << OLE2_SHIFT_8));
}

static inline u32 ole2_rd32(const u8 *p) {
    return (u32)p[0] |
           ((u32)p[1] << OLE2_SHIFT_8) |
           ((u32)p[OLE2_BYTE_2] << OLE2_SHIFT_16) |
           ((u32)p[OLE2_BYTE_3] << OLE2_SHIFT_24);
}

static inline u64 ole2_rd64(const u8 *p) {
    u64 lo = (u64)ole2_rd32(p);
    u64 hi = (u64)ole2_rd32(p + OLE2_U32_BYTES);
    return lo | (hi << OLE2_SHIFT_32);
}

static inline const u8 *ole2_sector_ptr(const Ole2File *f, u32 sec) {
    if (sec >= f->total_sectors) return 0;
    u64 off = ((u64)sec + 1ull) << f->sector_shift;
    if (off > (u64)f->len || (u64)f->len - off < (u64)f->sector_size) return 0;
    return f->data + (isize)off;
}

static inline b32 ole2_vis_mark(u8 *vis, u32 idx) {
    u32 bi = idx >> OLE2_BIT_SHIFT;
    u8 mask = (u8)(1u << (idx & OLE2_BIT_MASK));
    if (vis[bi] & mask) return 0;
    vis[bi] |= mask;
    return 1;
}

static inline Str ole2_decode_utf16le(Arena *a, const u8 *raw, u16 name_bytes) {
    if (name_bytes > OLE2_DIR_NAME_MAX_BYTES || (name_bytes & 1u) != 0u) return STR_EMPTY;
    i32 n_units = (i32)(name_bytes / OLE2_BYTE_2);
    while (n_units > 0 && ole2_rd16(raw + (isize)(n_units - 1) * OLE2_BYTE_2) == 0u) {
        n_units--;
    }
    if (n_units <= 0) return STR_EMPTY;

    u8 tmp[OLE2_UTF8_MAX_NAME];
    isize out_len = 0;
    for (i32 i = 0; i < n_units; ++i) {
        u32 u = (u32)ole2_rd16(raw + (isize)i * OLE2_BYTE_2);
        if (u == 0u) break;
        if (u >= (u32)OLE2_UTF16_HI_LO && u <= (u32)OLE2_UTF16_HI_HI && i + 1 < n_units) {
            u32 lo = (u32)ole2_rd16(raw + (isize)(i + 1) * OLE2_BYTE_2);
            if (lo >= (u32)OLE2_UTF16_LO_LO && lo <= (u32)OLE2_UTF16_LO_HI) {
                u = (u32)OLE2_UTF16_SURR_BASE +
                    (((u & (u32)OLE2_UTF16_SURR_MASK) << OLE2_UTF16_SURR_SHIFT) |
                     (lo & (u32)OLE2_UTF16_SURR_MASK));
                i++;
            }
        }
        u8 enc[UTF8_LEN_4];
        isize elen = utf8_encode(u, enc);
        if (out_len + elen >= OLE2_UTF8_MAX_NAME) break;
        mem_copy(tmp + out_len, enc, (usize)elen);
        out_len += elen;
    }
    return str_clone(a, str_make(tmp, out_len));
}

static inline b32 ole2_collect_fat_chain(const Ole2File *f, u32 start_sec, i32 max_secs,
                                         Arena *a, u32 **out_secs, i32 *out_count) {
    *out_secs  = 0;
    *out_count = 0;
    if (start_sec == OLE2_ENDOFCHAIN || start_sec == OLE2_FREESECT || max_secs <= 0) return 1;
    if (!f->fat || f->fat_count <= 0) return 0;

    u32 lim = u32_min((u32)f->fat_count, f->total_sectors);
    isize vis_bytes = ((isize)lim + OLE2_BIT_MASK) >> OLE2_BIT_SHIFT;
    if (vis_bytes <= 0) return 0;

    ArenaTemp scratch = arena_temp_begin(a);
    u8 *vis = arena_push(a, u8, vis_bytes);
    i32 count = 0;
    u32 cur = start_sec;
    while (cur != OLE2_ENDOFCHAIN && cur != OLE2_FREESECT) {
        if (cur >= lim || count >= max_secs || !ole2_vis_mark(vis, cur)) {
            arena_temp_end(scratch);
            return 0;
        }
        count++;
        cur = f->fat[cur];
    }
    arena_temp_end(scratch);

    if (count == 0) return 1;
    u32 *secs = arena_push_raw(a, u32, count);
    cur = start_sec;
    for (i32 i = 0; i < count; ++i) {
        secs[i] = cur;
        cur = f->fat[cur];
    }
    *out_secs  = secs;
    *out_count = count;
    return 1;
}

/* ---- Container Open, Find, Read ---- */

static inline b32 ole2_open(const u8 *data, isize len, Arena *a, Ole2File *out) {
    static const u8 kOle2Sig[OLE2_SIG_LEN] = {
        0xD0u, 0xCFu, 0x11u, 0xE0u, 0xA1u, 0xB1u, 0x1Au, 0xE1u,
    };
    if (out) mem_zero(out, sizeof(*out));
    if (!data || len < OLE2_HDR_SIZE || !a || !out) return 0;
    if (!mem_eq(data, kOle2Sig, OLE2_SIG_LEN)) return 0;

    u16 major_ver  = ole2_rd16(data + OLE2_HDR_MAJ_VER_OFF);
    u16 byte_ord   = ole2_rd16(data + OLE2_HDR_BYTE_ORD_OFF);
    u16 sec_shift  = ole2_rd16(data + OLE2_HDR_SEC_SHIFT_OFF);
    u16 mini_shift = ole2_rd16(data + OLE2_HDR_MINI_SHIFT_OFF);
    if (byte_ord != (u16)OLE2_BYTE_ORDER_LE) return 0;
    if (major_ver == (u16)OLE2_VER_3 && sec_shift != (u16)OLE2_V3_SEC_SHIFT) return 0;
    if (major_ver == (u16)OLE2_VER_4 && sec_shift != (u16)OLE2_V4_SEC_SHIFT) return 0;
    if (major_ver != (u16)OLE2_VER_3 && major_ver != (u16)OLE2_VER_4) return 0;
    if (mini_shift == 0u || mini_shift > sec_shift) return 0;

    u32 sector_size = 1u << sec_shift;
    if ((u64)len < (u64)sector_size) return 0;
    u64 n_secs = ((u64)len - (u64)sector_size) >> sec_shift;
    if (n_secs > (u64)OLE2_MAXREGSECT || n_secs > (u64)I32_MAX) return 0;

    u32 num_fat       = ole2_rd32(data + OLE2_HDR_NUM_FAT_OFF);
    u32 first_dir     = ole2_rd32(data + OLE2_HDR_FIRST_DIR_OFF);
    u32 mini_cutoff   = ole2_rd32(data + OLE2_HDR_MINI_CUT_OFF);
    u32 first_mfat    = ole2_rd32(data + OLE2_HDR_FIRST_MFAT_OFF);
    u32 num_mfat      = ole2_rd32(data + OLE2_HDR_NUM_MFAT_OFF);
    u32 first_difat   = ole2_rd32(data + OLE2_HDR_FIRST_DIF_OFF);
    u32 num_difat     = ole2_rd32(data + OLE2_HDR_NUM_DIF_OFF);

    if (num_fat == 0u || (u64)num_fat > n_secs || (u64)num_difat > n_secs || (u64)num_mfat > n_secs) {
        return 0;
    }

    ArenaTemp root_tmp = arena_temp_begin(a);
    Ole2File f;
    mem_zero(&f, sizeof(f));
    f.data              = data;
    f.len               = len;
    f.major_ver         = major_ver;
    f.sector_shift      = (u32)sec_shift;
    f.sector_size       = sector_size;
    f.mini_sector_shift = (u32)mini_shift;
    f.mini_sector_size  = 1u << mini_shift;
    f.mini_cutoff       = mini_cutoff;
    f.total_sectors     = (u32)n_secs;

    u32 entries_per_sec = sector_size / (u32)OLE2_U32_BYTES;
    if ((u64)num_fat > (u64)I32_MAX / (u64)entries_per_sec) {
        arena_temp_end(root_tmp);
        return 0;
    }
    f.fat_count = (i32)(num_fat * entries_per_sec);
    f.fat = arena_push_raw(a, u32, f.fat_count);

    u32 fat_loaded = 0u;
    for (i32 i = 0; i < OLE2_HDR_DIFAT_COUNT && fat_loaded < num_fat; ++i) {
        u32 fsec = ole2_rd32(data + OLE2_HDR_DIFAT_OFF + (isize)i * OLE2_U32_BYTES);
        if (fsec == OLE2_FREESECT || fsec == OLE2_ENDOFCHAIN) break;
        const u8 *sp = ole2_sector_ptr(&f, fsec);
        if (!sp) {
            arena_temp_end(root_tmp);
            return 0;
        }
        for (u32 j = 0u; j < entries_per_sec; ++j) {
            f.fat[fat_loaded * entries_per_sec + j] = ole2_rd32(sp + (isize)j * OLE2_U32_BYTES);
        }
        fat_loaded++;
    }

    if (fat_loaded < num_fat && num_difat > 0u &&
        first_difat != OLE2_ENDOFCHAIN && first_difat != OLE2_FREESECT) {
        ArenaTemp dtmp = arena_temp_begin(a);
        isize vis_bytes = ((isize)f.total_sectors + OLE2_BIT_MASK) >> OLE2_BIT_SHIFT;
        u8 *dvis = arena_push(a, u8, vis_bytes);
        u32 cur_dif = first_difat;
        u32 dif_step = 0u;
        u32 slots = entries_per_sec - 1u;
        while (fat_loaded < num_fat && cur_dif != OLE2_ENDOFCHAIN && cur_dif != OLE2_FREESECT) {
            if (dif_step >= num_difat || cur_dif >= f.total_sectors || !ole2_vis_mark(dvis, cur_dif)) {
                arena_temp_end(dtmp);
                arena_temp_end(root_tmp);
                return 0;
            }
            const u8 *dp = ole2_sector_ptr(&f, cur_dif);
            if (!dp) {
                arena_temp_end(dtmp);
                arena_temp_end(root_tmp);
                return 0;
            }
            for (u32 j = 0u; j < slots && fat_loaded < num_fat; ++j) {
                u32 fsec = ole2_rd32(dp + (isize)j * OLE2_U32_BYTES);
                if (fsec == OLE2_FREESECT || fsec == OLE2_ENDOFCHAIN) break;
                const u8 *sp = ole2_sector_ptr(&f, fsec);
                if (!sp) {
                    arena_temp_end(dtmp);
                    arena_temp_end(root_tmp);
                    return 0;
                }
                for (u32 k = 0u; k < entries_per_sec; ++k) {
                    f.fat[fat_loaded * entries_per_sec + k] = ole2_rd32(sp + (isize)k * OLE2_U32_BYTES);
                }
                fat_loaded++;
            }
            cur_dif = ole2_rd32(dp + (isize)slots * OLE2_U32_BYTES);
            dif_step++;
        }
        arena_temp_end(dtmp);
    }
    if (fat_loaded != num_fat) {
        arena_temp_end(root_tmp);
        return 0;
    }

    if (num_mfat > 0u && first_mfat != OLE2_ENDOFCHAIN && first_mfat != OLE2_FREESECT) {
        ArenaTemp mtmp = arena_temp_begin(a);
        u32 *msecs = 0;
        i32 mcnt = 0;
        if (!ole2_collect_fat_chain(&f, first_mfat, (i32)num_mfat, a, &msecs, &mcnt)) {
            arena_temp_end(mtmp);
            arena_temp_end(root_tmp);
            return 0;
        }
        if ((u64)mcnt > (u64)I32_MAX / (u64)entries_per_sec) {
            arena_temp_end(mtmp);
            arena_temp_end(root_tmp);
            return 0;
        }
        u32 *mfat = (mcnt > 0) ? arena_push_raw(a, u32, (isize)mcnt * (isize)entries_per_sec) : 0;
        for (i32 i = 0; i < mcnt; ++i) {
            const u8 *sp = ole2_sector_ptr(&f, msecs[i]);
            if (!sp) {
                arena_temp_end(mtmp);
                arena_temp_end(root_tmp);
                return 0;
            }
            for (u32 j = 0u; j < entries_per_sec; ++j) {
                mfat[(u32)i * entries_per_sec + j] = ole2_rd32(sp + (isize)j * OLE2_U32_BYTES);
            }
        }
        if (mcnt > 0) {
            f.minifat       = mfat;
            f.minifat_count = (i32)((u32)mcnt * entries_per_sec);
        } else {
            arena_temp_end(mtmp);
        }
    }

    u32 *dir_secs = 0;
    i32 dir_sec_cnt = 0;
    if (!ole2_collect_fat_chain(&f, first_dir, (i32)f.total_sectors, a, &dir_secs, &dir_sec_cnt) ||
        dir_sec_cnt <= 0) {
        arena_temp_end(root_tmp);
        return 0;
    }

    u32 dirs_per_sec = sector_size / (u32)OLE2_DIR_ENTRY_SIZE;
    if ((u64)dir_sec_cnt > (u64)I32_MAX / (u64)dirs_per_sec) {
        arena_temp_end(root_tmp);
        return 0;
    }
    f.entry_count = (i32)((u32)dir_sec_cnt * dirs_per_sec);
    f.entries = arena_push(a, Ole2Entry, f.entry_count);

    for (i32 s = 0; s < dir_sec_cnt; ++s) {
        const u8 *sp = ole2_sector_ptr(&f, dir_secs[s]);
        if (!sp) {
            arena_temp_end(root_tmp);
            return 0;
        }
        for (u32 d = 0u; d < dirs_per_sec; ++d) {
            const u8 *de = sp + (isize)d * OLE2_DIR_ENTRY_SIZE;
            Ole2Entry *ent = &f.entries[(u32)s * dirs_per_sec + d];
            ent->obj_type = de[OLE2_DIR_OBJ_TYPE_OFF];
            if (ent->obj_type == (u8)OLE2_OBJ_EMPTY) continue;
            u16 nbytes = ole2_rd16(de + OLE2_DIR_NAME_LEN_OFF);
            ent->name      = ole2_decode_utf16le(a, de, nbytes);
            ent->left_sib  = (i32)ole2_rd32(de + OLE2_DIR_LEFT_SIB_OFF);
            ent->right_sib = (i32)ole2_rd32(de + OLE2_DIR_RIGHT_SIB_OFF);
            ent->child     = (i32)ole2_rd32(de + OLE2_DIR_CHILD_OFF);
            ent->start_sec = ole2_rd32(de + OLE2_DIR_START_SEC_OFF);
            ent->size      = (major_ver == (u16)OLE2_VER_3)
                                 ? (u64)ole2_rd32(de + OLE2_DIR_SIZE_OFF)
                                 : ole2_rd64(de + OLE2_DIR_SIZE_OFF);
        }
    }

    if (f.entry_count <= 0 || f.entries[0].obj_type != (u8)OLE2_OBJ_ROOT) {
        arena_temp_end(root_tmp);
        return 0;
    }

    f.mini_stream_size = f.entries[0].size;
    if (f.mini_stream_size > 0u &&
        f.entries[0].start_sec != OLE2_ENDOFCHAIN &&
        f.entries[0].start_sec != OLE2_FREESECT) {
        if (!ole2_collect_fat_chain(&f, f.entries[0].start_sec, (i32)f.total_sectors,
                                    a, &f.mini_stream_secs, &f.mini_stream_sec_count)) {
            arena_temp_end(root_tmp);
            return 0;
        }
    }

    *out = f;
    arena_temp_commit(root_tmp);
    return 1;
}

static inline b32 ole2_find(const Ole2File *f, Str utf8_name, i32 *out_idx) {
    if (out_idx) *out_idx = IDX_NONE;
    if (!f || !f->entries || f->entry_count <= 0 || utf8_name.len <= 0) return 0;
    for (i32 i = 0; i < f->entry_count; ++i) {
        if (f->entries[i].obj_type != (u8)OLE2_OBJ_STREAM) continue;
        if (str_eq_nocase(f->entries[i].name, utf8_name)) {
            if (out_idx) *out_idx = i;
            return 1;
        }
    }
    return 0;
}

static inline b32 ole2_read_stream(const Ole2File *f, i32 entry_idx, Arena *out_a,
                                   isize max_bytes, Str *out_bytes) {
    if (out_bytes) *out_bytes = STR_EMPTY;
    if (!f || !f->entries || !out_a || !out_bytes || max_bytes < 0) return 0;
    if (entry_idx < 0 || entry_idx >= f->entry_count) return 0;

    const Ole2Entry *e = &f->entries[entry_idx];
    if (e->obj_type != (u8)OLE2_OBJ_STREAM && e->obj_type != (u8)OLE2_OBJ_ROOT) return 0;
    if (e->size > (u64)max_bytes || e->size > (u64)(ISIZE_MAX - 1)) return 0;

    isize want = (isize)e->size;
    ArenaTemp out_tmp = arena_temp_begin(out_a);
    u8 *dst = arena_push_raw(out_a, u8, want + 1);
    if (want == 0) {
        dst[0] = 0u;
        *out_bytes = str_make(dst, 0);
        arena_temp_commit(out_tmp);
        return 1;
    }

    b32 use_mini = (e->obj_type == (u8)OLE2_OBJ_STREAM && e->size < (u64)f->mini_cutoff);
    const u32 *tbl = use_mini ? f->minifat : f->fat;
    u32 tbl_lim = use_mini ? (u32)f->minifat_count : u32_min((u32)f->fat_count, f->total_sectors);
    u32 chunk_sz = use_mini ? f->mini_sector_size : f->sector_size;
    if (!tbl || tbl_lim == 0u || chunk_sz == 0u) {
        arena_temp_end(out_tmp);
        return 0;
    }

    ArenaTemp vis_tmp = arena_temp_begin(out_a);
    isize vis_bytes = ((isize)tbl_lim + OLE2_BIT_MASK) >> OLE2_BIT_SHIFT;
    u8 *vis = arena_push(out_a, u8, vis_bytes);

    u32 cur = e->start_sec;
    isize done = 0;
    while (done < want) {
        if (cur == OLE2_ENDOFCHAIN || cur == OLE2_FREESECT || cur >= tbl_lim || !ole2_vis_mark(vis, cur)) {
            arena_temp_end(vis_tmp);
            arena_temp_end(out_tmp);
            return 0;
        }
        isize take = isize_min((isize)chunk_sz, want - done);
        const u8 *src = 0;
        if (use_mini) {
            u64 moff = (u64)cur << f->mini_sector_shift;
            u64 sec_idx = moff >> f->sector_shift;
            u64 in_sec = moff & ((u64)f->sector_size - 1ull);
            if (moff + (u64)take > f->mini_stream_size || sec_idx >= (u64)f->mini_stream_sec_count) {
                arena_temp_end(vis_tmp);
                arena_temp_end(out_tmp);
                return 0;
            }
            const u8 *sp = ole2_sector_ptr(f, f->mini_stream_secs[(isize)sec_idx]);
            if (!sp) {
                arena_temp_end(vis_tmp);
                arena_temp_end(out_tmp);
                return 0;
            }
            src = sp + (isize)in_sec;
        } else {
            src = ole2_sector_ptr(f, cur);
            if (!src) {
                arena_temp_end(vis_tmp);
                arena_temp_end(out_tmp);
                return 0;
            }
        }
        mem_copy(dst + done, src, (usize)take);
        done += take;
        cur = tbl[cur];
    }

    arena_temp_end(vis_tmp);
    dst[want] = 0u;
    *out_bytes = str_make(dst, want);
    arena_temp_commit(out_tmp);
    return 1;
}
