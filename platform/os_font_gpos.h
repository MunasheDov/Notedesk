/*
 * os_font_gpos.h — Pure C11 freestanding OpenType GPOS "kern" feature parser.
 *
 * Zero OS/libc headers, zero heap allocations.
 * Expects base.h and base_os.h types/constants (u8, u16, u32, i16, i32, i64,
 * isize, b32, OS_ASCII_GLYPH_CAP, OS_FONT_ADV_UNIT) to be included before this.
 */
#ifndef OS_FONT_GPOS_H
#define OS_FONT_GPOS_H

enum {
    GPOS_MAJOR_VERSION_1 = 1, GPOS_HDR_MIN_SIZE = 10, GPOS_HDR_FEAT_LIST_OFF = 6, GPOS_HDR_LOOK_LIST_OFF = 8,
    GPOS_U16_SIZE = 2, GPOS_U32_SIZE = 4, GPOS_BYTE_SHIFT = 8, GPOS_SHIFT_16 = 16, GPOS_SHIFT_24 = 24,
    GPOS_TAG_K = 0x6B, GPOS_TAG_E = 0x65, GPOS_TAG_R = 0x72, GPOS_TAG_N = 0x6E,
    GPOS_TAG_KERN_OFF_0 = 0, GPOS_TAG_KERN_OFF_1 = 1, GPOS_TAG_KERN_OFF_2 = 2, GPOS_TAG_KERN_OFF_3 = 3,
    GPOS_FEAT_REC_SIZE = 6, GPOS_FEAT_TAG_SIZE = 4, GPOS_FEAT_IDX_COUNT_OFF = 2, GPOS_FEAT_IDX_ARR_OFF = 4,
    GPOS_LOOKUP_HDR_SIZE = 6, GPOS_LOOKUP_COUNT_OFF = 4, GPOS_LOOKUP_SUB_ARR_OFF = 6,
    GPOS_LOOKUP_TYPE_PAIR = 2, GPOS_LOOKUP_TYPE_EXT = 9,
    GPOS_EXT_HDR_SIZE = 8, GPOS_EXT_FMT_1 = 1, GPOS_EXT_TYPE_OFF = 2, GPOS_EXT_SUB_OFF = 4,
    GPOS_COV_FMT_1 = 1, GPOS_COV_FMT_2 = 2, GPOS_COV_HDR_SIZE = 4,
    GPOS_COV_RANGE_SIZE = 6, GPOS_COV_RANGE_END_OFF = 2, GPOS_COV_RANGE_IDX_OFF = 4,
    GPOS_CDEF_FMT_1 = 1, GPOS_CDEF_FMT_2 = 2, GPOS_CDEF_F1_HDR_SIZE = 6, GPOS_CDEF_F1_CNT_OFF = 4,
    GPOS_CDEF_F2_HDR_SIZE = 4, GPOS_CDEF_RANGE_SIZE = 6, GPOS_CDEF_RANGE_END_OFF = 2, GPOS_CDEF_RANGE_CLS_OFF = 4,
    GPOS_VAL_LOW8_BITS = 8, GPOS_VAL_XADV_MASK = 0x0004, GPOS_VAL_XY_PLACE_MASK = 0x0003,
    GPOS_PAIR_FMT_1 = 1, GPOS_PAIR_FMT_2 = 2, GPOS_PAIR_F1_HDR_SIZE = 10,
    GPOS_PAIR_F1_COV_OFF = 2, GPOS_PAIR_F1_VF1_OFF = 4, GPOS_PAIR_F1_VF2_OFF = 6, GPOS_PAIR_F1_CNT_OFF = 8,
    GPOS_PAIR_F2_HDR_SIZE = 16, GPOS_PAIR_F2_COV_OFF = 2, GPOS_PAIR_F2_VF1_OFF = 4, GPOS_PAIR_F2_VF2_OFF = 6,
    GPOS_PAIR_F2_CD1_OFF = 8, GPOS_PAIR_F2_CD2_OFF = 10, GPOS_PAIR_F2_C1CNT_OFF = 12, GPOS_PAIR_F2_C2CNT_OFF = 14,
    GPOS_MAX_LOOKUPS = 64, GPOS_SEEN_BYTES = 32, GPOS_SEEN_INDEX_CAP = 256,
    GPOS_BYTE_BITS = 8, GPOS_BYTE_MASK = 7, GPOS_HALF_DIV = 2,
};

static inline u16 gpos_u16(const u8 *data, isize len, isize off) {
    if (off < 0 || off + GPOS_U16_SIZE > len) return 0;
    return (u16)(((u16)data[off] << GPOS_BYTE_SHIFT) | (u16)data[off + 1]);
}

static inline i16 gpos_i16(const u8 *data, isize len, isize off) {
    return (i16)gpos_u16(data, len, off);
}

static inline u32 gpos_u32(const u8 *data, isize len, isize off) {
    if (off < 0 || off + GPOS_U32_SIZE > len) return 0;
    return ((u32)data[off] << GPOS_SHIFT_24) |
           ((u32)data[off + 1] << GPOS_SHIFT_16) |
           ((u32)data[off + GPOS_U16_SIZE] << GPOS_BYTE_SHIFT) |
           (u32)data[off + GPOS_U16_SIZE + 1];
}

static inline i32 gpos_coverage_index(const u8 *data, isize len, isize cov_off, u16 gid) {
    if (cov_off < 0 || cov_off + GPOS_COV_HDR_SIZE > len) return -1;
    u16 fmt = gpos_u16(data, len, cov_off);
    u16 cnt = gpos_u16(data, len, cov_off + GPOS_U16_SIZE);
    isize base = cov_off + GPOS_COV_HDR_SIZE;
    if (fmt == GPOS_COV_FMT_1) {
        if (base + (isize)cnt * GPOS_U16_SIZE > len) return -1;
        i32 lo = 0, hi = (i32)cnt - 1;
        while (lo <= hi) {
            i32 mid = lo + (hi - lo) / GPOS_HALF_DIV;
            u16 g = gpos_u16(data, len, base + (isize)mid * GPOS_U16_SIZE);
            if (gid == g) return mid;
            if (gid < g) hi = mid - 1;
            else lo = mid + 1;
        }
        return -1;
    }
    if (fmt == GPOS_COV_FMT_2) {
        if (base + (isize)cnt * GPOS_COV_RANGE_SIZE > len) return -1;
        i32 lo = 0, hi = (i32)cnt - 1;
        while (lo <= hi) {
            i32 mid = lo + (hi - lo) / GPOS_HALF_DIV;
            isize rec = base + (isize)mid * GPOS_COV_RANGE_SIZE;
            u16 start_g = gpos_u16(data, len, rec);
            u16 end_g = gpos_u16(data, len, rec + GPOS_COV_RANGE_END_OFF);
            if (gid < start_g) hi = mid - 1;
            else if (gid > end_g) lo = mid + 1;
            else return (i32)gpos_u16(data, len, rec + GPOS_COV_RANGE_IDX_OFF) + (i32)(gid - start_g);
        }
        return -1;
    }
    return -1;
}

static inline u16 gpos_class_def(const u8 *data, isize len, isize cdef_off, u16 gid) {
    if (cdef_off < 0 || cdef_off + GPOS_U16_SIZE > len) return 0;
    u16 fmt = gpos_u16(data, len, cdef_off);
    if (fmt == GPOS_CDEF_FMT_1) {
        if (cdef_off + GPOS_CDEF_F1_HDR_SIZE > len) return 0;
        u16 start_g = gpos_u16(data, len, cdef_off + GPOS_U16_SIZE);
        u16 cnt = gpos_u16(data, len, cdef_off + GPOS_CDEF_F1_CNT_OFF);
        if (gid < start_g || (u32)(gid - start_g) >= (u32)cnt) return 0;
        isize off = cdef_off + GPOS_CDEF_F1_HDR_SIZE + (isize)(gid - start_g) * GPOS_U16_SIZE;
        return gpos_u16(data, len, off);
    }
    if (fmt == GPOS_CDEF_FMT_2) {
        if (cdef_off + GPOS_CDEF_F2_HDR_SIZE > len) return 0;
        u16 cnt = gpos_u16(data, len, cdef_off + GPOS_U16_SIZE);
        isize base = cdef_off + GPOS_CDEF_F2_HDR_SIZE;
        if (base + (isize)cnt * GPOS_CDEF_RANGE_SIZE > len) return 0;
        i32 lo = 0, hi = (i32)cnt - 1;
        while (lo <= hi) {
            i32 mid = lo + (hi - lo) / GPOS_HALF_DIV;
            isize rec = base + (isize)mid * GPOS_CDEF_RANGE_SIZE;
            u16 start_g = gpos_u16(data, len, rec);
            u16 end_g = gpos_u16(data, len, rec + GPOS_CDEF_RANGE_END_OFF);
            if (gid < start_g) hi = mid - 1;
            else if (gid > end_g) lo = mid + 1;
            else return gpos_u16(data, len, rec + GPOS_CDEF_RANGE_CLS_OFF);
        }
        return 0;
    }
    return 0;
}

static inline isize gpos_val_record_size(u16 vf) {
    isize bits = 0;
    for (u16 i = 0; i < GPOS_VAL_LOW8_BITS; i++) {
        if (vf & (u16)(1u << i)) bits++;
    }
    return bits * GPOS_U16_SIZE;
}

static inline i16 gpos_val_record_xadv(const u8 *data, isize len, isize off, u16 vf) {
    if ((vf & GPOS_VAL_XADV_MASK) == 0) return 0;
    isize skip = 0;
    u16 pre = (u16)(vf & GPOS_VAL_XY_PLACE_MASK);
    if (pre & 1u) skip++;
    if (pre & (1u << 1)) skip++;
    return gpos_i16(data, len, off + skip * GPOS_U16_SIZE);
}

static inline b32 gpos_pair_pos_lookup(const u8 *data, isize len, isize sub_off,
                                       u16 gid1, u16 gid2, i16 *out_xadv) {
    if (sub_off < 0 || sub_off + GPOS_U16_SIZE > len) return 0;
    u16 fmt = gpos_u16(data, len, sub_off);
    if (fmt == GPOS_PAIR_FMT_1) {
        if (sub_off + GPOS_PAIR_F1_HDR_SIZE > len) return 0;
        isize cov_off = sub_off + (isize)gpos_u16(data, len, sub_off + GPOS_PAIR_F1_COV_OFF);
        u16 vf1 = gpos_u16(data, len, sub_off + GPOS_PAIR_F1_VF1_OFF);
        u16 vf2 = gpos_u16(data, len, sub_off + GPOS_PAIR_F1_VF2_OFF);
        u16 pset_cnt = gpos_u16(data, len, sub_off + GPOS_PAIR_F1_CNT_OFF);
        i32 cov_idx = gpos_coverage_index(data, len, cov_off, gid1);
        if (cov_idx < 0 || cov_idx >= (i32)pset_cnt) return 0;
        isize pset_ptr = sub_off + GPOS_PAIR_F1_HDR_SIZE + (isize)cov_idx * GPOS_U16_SIZE;
        if (pset_ptr + GPOS_U16_SIZE > len) return 0;
        isize pset_off = sub_off + (isize)gpos_u16(data, len, pset_ptr);
        if (pset_off + GPOS_U16_SIZE > len) return 0;
        u16 pv_cnt = gpos_u16(data, len, pset_off);
        isize vr1_sz = gpos_val_record_size(vf1);
        isize pv_sz = GPOS_U16_SIZE + vr1_sz + gpos_val_record_size(vf2);
        isize pv_base = pset_off + GPOS_U16_SIZE;
        if (pv_base + (isize)pv_cnt * pv_sz > len) return 0;
        i32 lo = 0, hi = (i32)pv_cnt - 1;
        while (lo <= hi) {
            i32 mid = lo + (hi - lo) / GPOS_HALF_DIV;
            isize rec = pv_base + (isize)mid * pv_sz;
            u16 sec = gpos_u16(data, len, rec);
            if (gid2 == sec) {
                *out_xadv = gpos_val_record_xadv(data, len, rec + GPOS_U16_SIZE, vf1);
                return 1;
            }
            if (gid2 < sec) hi = mid - 1;
            else lo = mid + 1;
        }
        return 0;
    }
    if (fmt == GPOS_PAIR_FMT_2) {
        if (sub_off + GPOS_PAIR_F2_HDR_SIZE > len) return 0;
        isize cov_off = sub_off + (isize)gpos_u16(data, len, sub_off + GPOS_PAIR_F2_COV_OFF);
        if (gpos_coverage_index(data, len, cov_off, gid1) < 0) return 0;
        u16 vf1 = gpos_u16(data, len, sub_off + GPOS_PAIR_F2_VF1_OFF);
        u16 vf2 = gpos_u16(data, len, sub_off + GPOS_PAIR_F2_VF2_OFF);
        isize cd1_off = sub_off + (isize)gpos_u16(data, len, sub_off + GPOS_PAIR_F2_CD1_OFF);
        isize cd2_off = sub_off + (isize)gpos_u16(data, len, sub_off + GPOS_PAIR_F2_CD2_OFF);
        u16 c1_cnt = gpos_u16(data, len, sub_off + GPOS_PAIR_F2_C1CNT_OFF);
        u16 c2_cnt = gpos_u16(data, len, sub_off + GPOS_PAIR_F2_C2CNT_OFF);
        u16 c1 = gpos_class_def(data, len, cd1_off, gid1);
        u16 c2 = gpos_class_def(data, len, cd2_off, gid2);
        if (c1 >= c1_cnt || c2 >= c2_cnt) return 0;
        isize c2_rec_sz = gpos_val_record_size(vf1) + gpos_val_record_size(vf2);
        isize vr1_off = sub_off + GPOS_PAIR_F2_HDR_SIZE +
                        ((isize)c1 * (isize)c2_cnt + (isize)c2) * c2_rec_sz;
        if (vr1_off + c2_rec_sz > len) return 0;
        i16 xadv = gpos_val_record_xadv(data, len, vr1_off, vf1);
        if (xadv != 0) {
            *out_xadv = xadv;
            return 1;
        }
        return 0;
    }
    return 0;
}

static inline i32 gpos_eval_lookup_pair(const u8 *data, isize len, isize lookup_off,
                                        u16 gid1, u16 gid2) {
    if (lookup_off < 0 || lookup_off + GPOS_LOOKUP_HDR_SIZE > len) return 0;
    u16 ltype = gpos_u16(data, len, lookup_off);
    u16 sub_cnt = gpos_u16(data, len, lookup_off + GPOS_LOOKUP_COUNT_OFF);
    if (ltype != GPOS_LOOKUP_TYPE_PAIR && ltype != GPOS_LOOKUP_TYPE_EXT) return 0;
    for (u16 i = 0; i < sub_cnt; i++) {
        isize sub_ptr = lookup_off + GPOS_LOOKUP_SUB_ARR_OFF + (isize)i * GPOS_U16_SIZE;
        if (sub_ptr + GPOS_U16_SIZE > len) break;
        isize sub_off = lookup_off + (isize)gpos_u16(data, len, sub_ptr);
        if (ltype == GPOS_LOOKUP_TYPE_EXT) {
            if (sub_off + GPOS_EXT_HDR_SIZE > len) continue;
            if (gpos_u16(data, len, sub_off) != GPOS_EXT_FMT_1) continue;
            if (gpos_u16(data, len, sub_off + GPOS_EXT_TYPE_OFF) != GPOS_LOOKUP_TYPE_PAIR) continue;
            sub_off += (isize)gpos_u32(data, len, sub_off + GPOS_EXT_SUB_OFF);
        }
        i16 xadv = 0;
        if (gpos_pair_pos_lookup(data, len, sub_off, gid1, gid2, &xadv)) {
            return (i32)xadv;
        }
    }
    return 0;
}

static inline u16 gpos_collect_kern_lookups(const u8 *gpos, isize len,
                                            u16 out_lookups[GPOS_MAX_LOOKUPS]) {
    if (!gpos || len < GPOS_HDR_MIN_SIZE) return 0;
    if (gpos_u16(gpos, len, 0) != GPOS_MAJOR_VERSION_1) return 0;
    isize feat_list = (isize)gpos_u16(gpos, len, GPOS_HDR_FEAT_LIST_OFF);
    if (feat_list + GPOS_U16_SIZE > len) return 0;
    u16 feat_cnt = gpos_u16(gpos, len, feat_list);
    u8 seen[GPOS_SEEN_BYTES] = {0};
    u16 n_out = 0;
    for (u16 i = 0; i < feat_cnt; i++) {
        isize rec = feat_list + GPOS_U16_SIZE + (isize)i * GPOS_FEAT_REC_SIZE;
        if (rec + GPOS_FEAT_REC_SIZE > len) break;
        if (gpos[rec + GPOS_TAG_KERN_OFF_0] != GPOS_TAG_K ||
            gpos[rec + GPOS_TAG_KERN_OFF_1] != GPOS_TAG_E ||
            gpos[rec + GPOS_TAG_KERN_OFF_2] != GPOS_TAG_R ||
            gpos[rec + GPOS_TAG_KERN_OFF_3] != GPOS_TAG_N) {
            continue;
        }
        isize feat_off = feat_list + (isize)gpos_u16(gpos, len, rec + GPOS_FEAT_TAG_SIZE);
        if (feat_off + GPOS_FEAT_IDX_ARR_OFF > len) continue;
        u16 l_cnt = gpos_u16(gpos, len, feat_off + GPOS_FEAT_IDX_COUNT_OFF);
        for (u16 j = 0; j < l_cnt; j++) {
            u16 li = gpos_u16(gpos, len, feat_off + GPOS_FEAT_IDX_ARR_OFF + (isize)j * GPOS_U16_SIZE);
            if (li >= GPOS_SEEN_INDEX_CAP || n_out >= GPOS_MAX_LOOKUPS) continue;
            u8 bit = (u8)(1u << (li & GPOS_BYTE_MASK));
            if (seen[li / GPOS_BYTE_BITS] & bit) continue;
            seen[li / GPOS_BYTE_BITS] |= bit;
            out_lookups[n_out++] = li;
        }
    }
    return n_out;
}

static inline i32 os_gpos_lookup_pair_funit(const u8 *gpos, isize len, u16 gid1, u16 gid2) {
    u16 lookups[GPOS_MAX_LOOKUPS];
    u16 n_lookups = gpos_collect_kern_lookups(gpos, len, lookups);
    if (n_lookups == 0) return 0;
    isize look_list = (isize)gpos_u16(gpos, len, GPOS_HDR_LOOK_LIST_OFF);
    if (look_list + GPOS_U16_SIZE > len) return 0;
    u16 total = gpos_u16(gpos, len, look_list);
    i32 sum = 0;
    for (u16 i = 0; i < n_lookups; i++) {
        if (lookups[i] >= total) continue;
        isize loff = look_list + (isize)gpos_u16(gpos, len,
                     look_list + GPOS_U16_SIZE + (isize)lookups[i] * GPOS_U16_SIZE);
        sum += gpos_eval_lookup_pair(gpos, len, loff, gid1, gid2);
    }
    return sum;
}

static inline i32 os_gpos_scale_26_6(i32 funits, i32 units_per_em, i32 px) {
    if (funits == 0 || units_per_em <= 0 || px <= 0) return 0;
    i64 num = (i64)funits * (i64)px * (i64)OS_FONT_ADV_UNIT;
    i64 bias = (funits >= 0) ? (i64)(units_per_em / GPOS_HALF_DIV)
                             : -(i64)(units_per_em / GPOS_HALF_DIV);
    return (i32)((num + bias) / (i64)units_per_em);
}

static inline i32 os_gpos_lookup_pair_26_6(const u8 *gpos, isize len, u16 gid1, u16 gid2,
                                           i32 units_per_em, i32 px) {
    i32 funits = os_gpos_lookup_pair_funit(gpos, len, gid1, gid2);
    return os_gpos_scale_26_6(funits, units_per_em, px);
}

static inline b32 os_gpos_fill_ascii_kern(const u8 *gpos, isize len,
                                          const u16 ascii_gids[OS_ASCII_GLYPH_CAP],
                                          i32 units_per_em, i32 px,
                                          i16 out_kern_26_6[OS_ASCII_GLYPH_CAP][OS_ASCII_GLYPH_CAP]) {
    u16 lookups[GPOS_MAX_LOOKUPS];
    u16 n_lookups = gpos_collect_kern_lookups(gpos, len, lookups);
    if (n_lookups == 0) return 0;
    isize look_list = (isize)gpos_u16(gpos, len, GPOS_HDR_LOOK_LIST_OFF);
    if (look_list + GPOS_U16_SIZE > len) return 0;
    u16 total = gpos_u16(gpos, len, look_list);
    for (i32 i = 0; i < OS_ASCII_GLYPH_CAP; i++) {
        u16 g1 = ascii_gids[i];
        if (g1 == 0) continue;
        for (i32 j = 0; j < OS_ASCII_GLYPH_CAP; j++) {
            u16 g2 = ascii_gids[j];
            if (g2 == 0) continue;
            i32 funits = 0;
            for (u16 k = 0; k < n_lookups; k++) {
                if (lookups[k] >= total) continue;
                isize loff = look_list + (isize)gpos_u16(gpos, len,
                             look_list + GPOS_U16_SIZE + (isize)lookups[k] * GPOS_U16_SIZE);
                funits += gpos_eval_lookup_pair(gpos, len, loff, g1, g2);
            }
            out_kern_26_6[i][j] = (i16)os_gpos_scale_26_6(funits, units_per_em, px);
        }
    }
    return 1;
}

static inline void gpos_accum_subtable_ascii(const u8 *data, isize len, isize sub_off,
                                             const u16 ascii_gids[OS_ASCII_GLYPH_CAP],
                                             i16 *out_mat, u8 *matched_mat) {
    if (sub_off < 0 || sub_off + GPOS_U16_SIZE > len) return;
    u16 fmt = gpos_u16(data, len, sub_off);
    if (fmt == GPOS_PAIR_FMT_1) {
        if (sub_off + GPOS_PAIR_F1_HDR_SIZE > len) return;
        isize cov_off = sub_off + (isize)gpos_u16(data, len, sub_off + GPOS_PAIR_F1_COV_OFF);
        u16 vf1 = gpos_u16(data, len, sub_off + GPOS_PAIR_F1_VF1_OFF);
        u16 vf2 = gpos_u16(data, len, sub_off + GPOS_PAIR_F1_VF2_OFF);
        u16 pset_cnt = gpos_u16(data, len, sub_off + GPOS_PAIR_F1_CNT_OFF);
        isize vr1_sz = gpos_val_record_size(vf1);
        isize pv_sz = GPOS_U16_SIZE + vr1_sz + gpos_val_record_size(vf2);
        for (i32 i = 0; i < OS_ASCII_GLYPH_CAP; ++i) {
            u16 g1 = ascii_gids[i];
            if (g1 == 0) continue;
            i32 cov_idx = gpos_coverage_index(data, len, cov_off, g1);
            if (cov_idx < 0 || cov_idx >= (i32)pset_cnt) continue;
            isize pset_ptr = sub_off + GPOS_PAIR_F1_HDR_SIZE + (isize)cov_idx * GPOS_U16_SIZE;
            if (pset_ptr + GPOS_U16_SIZE > len) continue;
            isize pset_off = sub_off + (isize)gpos_u16(data, len, pset_ptr);
            if (pset_off + GPOS_U16_SIZE > len) continue;
            u16 pv_cnt = gpos_u16(data, len, pset_off);
            isize pv_base = pset_off + GPOS_U16_SIZE;
            if (pv_base + (isize)pv_cnt * pv_sz > len) continue;
            for (i32 j = 0; j < OS_ASCII_GLYPH_CAP; ++j) {
                i32 cell = i * OS_ASCII_GLYPH_CAP + j;
                u16 g2 = ascii_gids[j];
                if (g2 == 0 || matched_mat[cell]) continue;
                i32 lo = 0;
                i32 hi = (i32)pv_cnt - 1;
                while (lo <= hi) {
                    i32 mid = lo + (hi - lo) / GPOS_HALF_DIV;
                    isize rec = pv_base + (isize)mid * pv_sz;
                    u16 sec = gpos_u16(data, len, rec);
                    if (g2 == sec) {
                        out_mat[cell] = (i16)(out_mat[cell] + gpos_val_record_xadv(data, len, rec + GPOS_U16_SIZE, vf1));
                        matched_mat[cell] = 1;
                        break;
                    }
                    if (g2 < sec) hi = mid - 1;
                    else lo = mid + 1;
                }
            }
        }
    } else if (fmt == GPOS_PAIR_FMT_2) {
        if (sub_off + GPOS_PAIR_F2_HDR_SIZE > len) return;
        isize cov_off = sub_off + (isize)gpos_u16(data, len, sub_off + GPOS_PAIR_F2_COV_OFF);
        u16 vf1 = gpos_u16(data, len, sub_off + GPOS_PAIR_F2_VF1_OFF);
        u16 vf2 = gpos_u16(data, len, sub_off + GPOS_PAIR_F2_VF2_OFF);
        isize cd1_off = sub_off + (isize)gpos_u16(data, len, sub_off + GPOS_PAIR_F2_CD1_OFF);
        isize cd2_off = sub_off + (isize)gpos_u16(data, len, sub_off + GPOS_PAIR_F2_CD2_OFF);
        u16 c1_cnt = gpos_u16(data, len, sub_off + GPOS_PAIR_F2_C1CNT_OFF);
        u16 c2_cnt = gpos_u16(data, len, sub_off + GPOS_PAIR_F2_C2CNT_OFF);
        isize c2_rec_sz = gpos_val_record_size(vf1) + gpos_val_record_size(vf2);
        isize table_base = sub_off + GPOS_PAIR_F2_HDR_SIZE;
        if (c2_rec_sz <= 0 || table_base + (isize)c1_cnt * (isize)c2_cnt * c2_rec_sz > len) return;

        u8 cov_ok[OS_ASCII_GLYPH_CAP];
        u16 c1_arr[OS_ASCII_GLYPH_CAP];
        u16 c2_arr[OS_ASCII_GLYPH_CAP];
        for (i32 i = 0; i < OS_ASCII_GLYPH_CAP; ++i) {
            u16 g = ascii_gids[i];
            cov_ok[i] = (g != 0 && gpos_coverage_index(data, len, cov_off, g) >= 0) ? 1u : 0u;
            c1_arr[i] = cov_ok[i] ? gpos_class_def(data, len, cd1_off, g) : c1_cnt;
            c2_arr[i] = (g != 0) ? gpos_class_def(data, len, cd2_off, g) : c2_cnt;
        }
        for (i32 i = 0; i < OS_ASCII_GLYPH_CAP; ++i) {
            u16 c1 = c1_arr[i];
            if (!cov_ok[i] || c1 >= c1_cnt) continue;
            isize row_base = table_base + (isize)c1 * (isize)c2_cnt * c2_rec_sz;
            i32 cell_row = i * OS_ASCII_GLYPH_CAP;
            for (i32 j = 0; j < OS_ASCII_GLYPH_CAP; ++j) {
                u16 c2 = c2_arr[j];
                if (c2 >= c2_cnt || matched_mat[cell_row + j]) continue;
                i16 xadv = gpos_val_record_xadv(data, len, row_base + (isize)c2 * c2_rec_sz, vf1);
                if (xadv != 0) {
                    out_mat[cell_row + j] = (i16)(out_mat[cell_row + j] + xadv);
                    matched_mat[cell_row + j] = 1;
                }
            }
        }
    }
}

static inline b32 os_gpos_extract_ascii_kern_pairs(const u8 *gpos, isize len,
                                                   const u16 ascii_gids[OS_ASCII_GLYPH_CAP],
                                                   u8 *out_left, u8 *out_right, i16 *out_funits,
                                                   i32 max_pairs, i32 *out_count) {
    if (out_count) *out_count = 0;
    u16 lookups[GPOS_MAX_LOOKUPS];
    u16 n_lookups = gpos_collect_kern_lookups(gpos, len, lookups);
    if (n_lookups == 0) return 0;
    isize look_list = (isize)gpos_u16(gpos, len, GPOS_HDR_LOOK_LIST_OFF);
    if (look_list + GPOS_U16_SIZE > len) return 0;
    u16 total = gpos_u16(gpos, len, look_list);

    ArenaTemp scratch = scratch_begin(0, 0);
    isize cells = (isize)OS_ASCII_GLYPH_CAP * (isize)OS_ASCII_GLYPH_CAP;
    i16 *mat = arena_push(scratch.arena, i16, cells);
    u8 *matched = arena_push(scratch.arena, u8, cells);
    for (u16 k = 0; k < n_lookups; ++k) {
        if (lookups[k] >= total) continue;
        isize loff = look_list + (isize)gpos_u16(gpos, len,
                     look_list + GPOS_U16_SIZE + (isize)lookups[k] * GPOS_U16_SIZE);
        if (loff < 0 || loff + GPOS_LOOKUP_HDR_SIZE > len) continue;
        u16 ltype = gpos_u16(gpos, len, loff);
        u16 sub_cnt = gpos_u16(gpos, len, loff + GPOS_LOOKUP_COUNT_OFF);
        if (ltype != GPOS_LOOKUP_TYPE_PAIR && ltype != GPOS_LOOKUP_TYPE_EXT) continue;
        mem_zero(matched, (usize)cells);
        for (u16 si = 0; si < sub_cnt; ++si) {
            isize sub_ptr = loff + GPOS_LOOKUP_SUB_ARR_OFF + (isize)si * GPOS_U16_SIZE;
            if (sub_ptr + GPOS_U16_SIZE > len) break;
            isize sub_off = loff + (isize)gpos_u16(gpos, len, sub_ptr);
            if (ltype == GPOS_LOOKUP_TYPE_EXT) {
                if (sub_off + GPOS_EXT_HDR_SIZE > len) continue;
                if (gpos_u16(gpos, len, sub_off) != GPOS_EXT_FMT_1) continue;
                if (gpos_u16(gpos, len, sub_off + GPOS_EXT_TYPE_OFF) != GPOS_LOOKUP_TYPE_PAIR) continue;
                sub_off += (isize)gpos_u32(gpos, len, sub_off + GPOS_EXT_SUB_OFF);
            }
            gpos_accum_subtable_ascii(gpos, len, sub_off, ascii_gids, mat, matched);
        }
    }

    i32 count = 0;
    for (i32 i = 0; i < OS_ASCII_GLYPH_CAP; ++i) {
        for (i32 j = 0; j < OS_ASCII_GLYPH_CAP; ++j) {
            i16 fv = mat[i * OS_ASCII_GLYPH_CAP + j];
            if (fv != 0 && count < max_pairs) {
                out_left[count]   = (u8)i;
                out_right[count]  = (u8)j;
                out_funits[count] = fv;
                count++;
            }
        }
    }
    scratch_end(scratch);
    if (out_count) *out_count = count;
    return 1;
}

#endif /* OS_FONT_GPOS_H */
