#pragma once

/*
 * app/note_doc_enc.h — Multi-Encoding Detection, Decode/Encode & Smarter Binary Detection (Pure C11).
 *
 * Included by app/note_doc.c and app/note_doc_batch.h (within app/note_doc.c translation unit).
 * Supports UTF-8, UTF-8 with BOM, UTF-16 LE/BE (BOM + BOM-less heuristic, full surrogate pairs),
 * and Windows-1252 (full 0x80..0x9F table + Latin-1 0xA0..0xFF), with ANSI CSI/SGR-aware binary detection.
 */

enum {
    DOC_ENC_BOM16_LEN        = 2,
    DOC_ENC_BOM32_LEN        = 4,
    DOC_ENC_BOM16_FF         = 0xFF,
    DOC_ENC_BOM16_FE         = 0xFE,
    DOC_ENC_ESC              = 0x1B,
    DOC_ENC_ANSI_MAX_LEN     = 32,
    DOC_ENC_CSI_PARAM_LO     = 0x30,
    DOC_ENC_CSI_PARAM_HI     = 0x3F,
    DOC_ENC_CSI_INTER_LO     = 0x20,
    DOC_ENC_CSI_INTER_HI     = 0x2F,
    DOC_ENC_CSI_FINAL_LO     = 0x40,
    DOC_ENC_CSI_FINAL_HI     = 0x7E,
    DOC_ENC_UTF16_MIN_HEUR   = 4,
    DOC_ENC_UTF16_EVEN_DIV   = 8,
    DOC_ENC_UTF16_BYTE_SHIFT = 8,
    DOC_ENC_UTF16_BYTE_MASK  = 0xFFu,
    DOC_ENC_SURR_HI_MIN      = 0xD800u,
    DOC_ENC_SURR_HI_MAX      = 0xDBFFu,
    DOC_ENC_SURR_LO_MIN      = 0xDC00u,
    DOC_ENC_SURR_LO_MAX      = 0xDFFFu,
    DOC_ENC_SURR_SHIFT       = 10,
    DOC_ENC_SURR_MASK        = 0x3FFu,
    DOC_ENC_UTF16_MAX_EXP    = 3,
    DOC_ENC_W1252_MIN        = 0x80u,
    DOC_ENC_W1252_TBL_LEN    = 32,
    DOC_ENC_W1252_LATIN1_MIN = 0xA0u,
    DOC_ENC_W1252_LATIN1_MAX = 0xFFu,
    DOC_ENC_W1252_FALLBACK   = '?',
};

static const u16 kDocWin1252Table[DOC_ENC_W1252_TBL_LEN] = {
    0x20ACu, 0x0081u, 0x201Au, 0x0192u, 0x201Eu, 0x2026u, 0x2020u, 0x2021u,
    0x02C6u, 0x2030u, 0x0160u, 0x2039u, 0x0152u, 0x008Du, 0x017Du, 0x008Fu,
    0x0090u, 0x2018u, 0x2019u, 0x201Cu, 0x201Du, 0x2022u, 0x2013u, 0x2014u,
    0x02DCu, 0x2122u, 0x0161u, 0x203Au, 0x0153u, 0x009Du, 0x017Eu, 0x0178u,
};

static inline b32 doc_enc_has_bom(NoteEncoding enc) {
    return (enc == NOTE_ENC_UTF8_BOM || enc == NOTE_ENC_UTF16_LE || enc == NOTE_ENC_UTF16_BE) ? 1 : 0;
}

static b32 doc_has_utf8_bom(const u8 *data, i64 size) {
    return (data && size >= DOC_UTF8_BOM_LEN &&
            data[0] == DOC_BOM_B0 && data[1] == DOC_BOM_B1 && data[2] == DOC_BOM_B2) ? 1 : 0;
}

static b32 doc_has_utf16_le_bom(const u8 *data, i64 size) {
    if (!data || size < DOC_ENC_BOM16_LEN) return 0;
    if (data[0] != DOC_ENC_BOM16_FF || data[1] != DOC_ENC_BOM16_FE) return 0;
    if (size >= DOC_ENC_BOM32_LEN && data[DOC_ENC_BOM16_LEN] == 0 &&
        data[DOC_ENC_BOM16_LEN + 1] == 0) return 0;
    return 1;
}

static b32 doc_has_utf16_be_bom(const u8 *data, i64 size) {
    return (data && size >= DOC_ENC_BOM16_LEN &&
            data[0] == DOC_ENC_BOM16_FE && data[1] == DOC_ENC_BOM16_FF) ? 1 : 0;
}

Str doc_encoding_label(NoteEncoding enc) {
    if (enc == NOTE_ENC_UTF8_BOM) return STR("UTF-8 BOM");
    if (enc == NOTE_ENC_UTF16_LE) return STR("UTF-16 LE");
    if (enc == NOTE_ENC_UTF16_BE) return STR("UTF-16 BE");
    if (enc == NOTE_ENC_WIN1252) return STR("Windows-1252");
    return STR("UTF-8");
}

static inline b32 doc_enc_is_text_cu(u16 cu) {
    return ((cu >= (u16)DOC_ASCII_CTRL_LIMIT && cu < (u16)DOC_ASCII_DEL) ||
            cu == '\t' || cu == '\n' || cu == '\r' || cu == '\f' || cu == '\v') ? 1 : 0;
}

static inline b32 doc_enc_is_bad_ctrl_cu(u16 cu) {
    return ((cu < (u16)DOC_ASCII_CTRL_LIMIT &&
             cu != '\t' && cu != '\n' && cu != '\r' && cu != '\f' && cu != '\v') ||
            cu == (u16)DOC_ASCII_DEL) ? 1 : 0;
}

static b32 doc_enc_detect_utf16_bomless(const u8 *data, i64 len, NoteEncoding *out_enc) {
    if (!data || len < DOC_ENC_UTF16_MIN_HEUR || (len & 1) != 0) return 0;
    i64 sample = i64_min(len, (i64)NOTE_SAMPLE_BYTES) & ~((i64)1);
    i64 pairs = sample / 2;
    if (pairs < 2) return 0;
    i64 even_zero = 0;
    i64 odd_zero = 0;
    i64 le_text = 0;
    i64 be_text = 0;
    i64 le_bad = 0;
    i64 be_bad = 0;
    for (i64 i = 0; i < sample; i += 2) {
        u8 b0 = data[i];
        u8 b1 = data[i + 1];
        if (b0 == 0 && b1 == 0) return 0;
        if (b0 == 0) even_zero++;
        if (b1 == 0) odd_zero++;
        u16 le = (u16)((u16)b0 | ((u16)b1 << DOC_ENC_UTF16_BYTE_SHIFT));
        u16 be = (u16)(((u16)b0 << DOC_ENC_UTF16_BYTE_SHIFT) | (u16)b1);
        if (doc_enc_is_text_cu(le)) le_text++;
        else if (doc_enc_is_bad_ctrl_cu(le)) le_bad++;
        if (doc_enc_is_text_cu(be)) be_text++;
        else if (doc_enc_is_bad_ctrl_cu(be)) be_bad++;
    }
    if (odd_zero * 2 >= pairs && even_zero * DOC_ENC_UTF16_EVEN_DIV <= pairs &&
        le_text * 2 >= pairs && le_bad == 0) {
        if (out_enc) *out_enc = NOTE_ENC_UTF16_LE;
        return 1;
    }
    if (even_zero * 2 >= pairs && odd_zero * DOC_ENC_UTF16_EVEN_DIV <= pairs &&
        be_text * 2 >= pairs && be_bad == 0) {
        if (out_enc) *out_enc = NOTE_ENC_UTF16_BE;
        return 1;
    }
    return 0;
}

static b32 doc_enc_is_utf16_bytes(const u8 *data, i64 len) {
    if (doc_has_utf16_le_bom(data, len) || doc_has_utf16_be_bom(data, len)) return 1;
    return doc_enc_detect_utf16_bomless(data, len, 0);
}

static i64 doc_enc_ansi_csi_len(const u8 *data, i64 pos, i64 limit) {
    if (pos + 1 >= limit || data[pos] != DOC_ENC_ESC || data[pos + 1] != '[') return 0;
    i64 j = pos + 2;
    i64 max_j = i64_min(limit, pos + (i64)DOC_ENC_ANSI_MAX_LEN);
    while (j < max_j && data[j] >= DOC_ENC_CSI_PARAM_LO && data[j] <= DOC_ENC_CSI_PARAM_HI) j++;
    while (j < max_j && data[j] >= DOC_ENC_CSI_INTER_LO && data[j] <= DOC_ENC_CSI_INTER_HI) j++;
    if (j < max_j && data[j] >= DOC_ENC_CSI_FINAL_LO && data[j] <= DOC_ENC_CSI_FINAL_HI) {
        return (j - pos) + 1;
    }
    if (j == limit) return j - pos;
    return 0;
}

static b32 doc_detect_binary(const u8 *data, i64 len) {
    if (!data || len <= 0) return 0;
    if (doc_enc_is_utf16_bytes(data, len)) return 0;
    i64 sample = i64_min(len, (i64)NOTE_SAMPLE_BYTES);
    i64 ctrl_cnt = 0;
    for (i64 i = 0; i < sample; ++i) {
        u8 b = data[i];
        if (b == 0) return 1;
        if (b == DOC_ENC_ESC) {
            i64 seq = doc_enc_ansi_csi_len(data, i, sample);
            if (seq > 0) {
                i += seq - 1;
                continue;
            }
        }
        if ((b < DOC_ASCII_CTRL_LIMIT &&
             b != '\t' && b != '\n' && b != '\r' && b != '\f' && b != '\v') ||
            b == DOC_ASCII_DEL) {
            ctrl_cnt++;
        }
    }
    return (ctrl_cnt * DOC_BIN_CTRL_RATIO_DIV) > sample;
}

static b32 doc_enc_is_valid_utf8(const u8 *data, i64 len, b32 truncated_sample) {
    i64 i = 0;
    while (i < len) {
        u8 c = data[i];
        if (c < UTF8_ASCII_LIMIT) {
            i++;
            continue;
        }
        i64 need = 0;
        u32 cp = 0;
        if ((c & UTF8_LEAD2_MASK) == UTF8_LEAD2_TAG) {
            need = UTF8_LEN_2;
            cp = (u32)(c & UTF8_LEAD2_VAL);
        } else if ((c & UTF8_LEAD3_MASK) == UTF8_LEAD3_TAG) {
            need = UTF8_LEN_3;
            cp = (u32)(c & UTF8_LEAD3_VAL);
        } else if ((c & UTF8_LEAD4_MASK) == UTF8_LEAD4_TAG) {
            need = UTF8_LEN_4;
            cp = (u32)(c & UTF8_LEAD4_VAL);
        } else {
            return 0;
        }
        if (i + need > len) return truncated_sample ? 1 : 0;
        for (i64 k = 1; k < need; ++k) {
            u8 cb = data[i + k];
            if ((cb & UTF8_CONT_MASK) != UTF8_CONT_TAG) return 0;
            cp = (cp << UTF8_SHIFT_1) | (u32)(cb & UTF8_CONT_VAL);
        }
        if (need == UTF8_LEN_2 && cp < UTF8_MIN_2) return 0;
        if (need == UTF8_LEN_3 && (cp < UTF8_MIN_3 || (cp >= UTF8_SURR_LO && cp <= UTF8_SURR_HI))) return 0;
        if (need == UTF8_LEN_4 && (cp < UTF8_MIN_4 || cp > UTF8_MAX_CP)) return 0;
        i += need;
    }
    return 1;
}

static void doc_enc_detect_auto(const u8 *data, i64 size, NoteEncoding *out_enc,
                                i64 *out_bom_len, b32 *out_is_binary) {
    *out_enc = NOTE_ENC_UTF8;
    *out_bom_len = 0;
    *out_is_binary = 0;
    if (!data || size <= 0) return;

    if (doc_has_utf8_bom(data, size)) {
        *out_enc = NOTE_ENC_UTF8_BOM;
        *out_bom_len = DOC_UTF8_BOM_LEN;
        *out_is_binary = doc_detect_binary(data + DOC_UTF8_BOM_LEN, size - DOC_UTF8_BOM_LEN);
        return;
    }
    if (doc_has_utf16_le_bom(data, size)) {
        *out_enc = NOTE_ENC_UTF16_LE;
        *out_bom_len = DOC_ENC_BOM16_LEN;
        return;
    }
    if (doc_has_utf16_be_bom(data, size)) {
        *out_enc = NOTE_ENC_UTF16_BE;
        *out_bom_len = DOC_ENC_BOM16_LEN;
        return;
    }
    NoteEncoding bomless = NOTE_ENC_UTF8;
    if (doc_enc_detect_utf16_bomless(data, size, &bomless)) {
        *out_enc = bomless;
        return;
    }
    if (doc_detect_binary(data, size)) {
        *out_is_binary = 1;
        return;
    }
    i64 scan = i64_min(size, (i64)NOTE_PREFETCH_BYTES);
    b32 trunc = (size > scan) ? 1 : 0;
    if (!doc_enc_is_valid_utf8(data, scan, trunc)) {
        *out_enc = NOTE_ENC_WIN1252;
    }
}

/* ---- UTF-16 & Windows-1252 Decoding to Heap UTF-8 ---- */

static b32 doc_enc_decode_utf16_alloc(const u8 *src, i64 len, b32 big_endian,
                                      u8 **out_buf, i64 *out_len, i64 *out_cap) {
    *out_buf = 0;
    *out_len = 0;
    *out_cap = 0;
    if (!src || len < DOC_ENC_BOM16_LEN) return 1;
    i64 units = len / 2;
    if (units > (i64)ISIZE_MAX / DOC_ENC_UTF16_MAX_EXP) return 0;
    i64 cap = units * DOC_ENC_UTF16_MAX_EXP;
    u8 *dst = (u8 *)os_mem_alloc((usize)cap);
    if (!dst) return 0;
    i64 out_n = 0;
    i64 i = 0;
    while (i + 1 < len) {
        u16 u0 = big_endian
                     ? (u16)(((u16)src[i] << DOC_ENC_UTF16_BYTE_SHIFT) | (u16)src[i + 1])
                     : (u16)((u16)src[i] | ((u16)src[i + 1] << DOC_ENC_UTF16_BYTE_SHIFT));
        i += 2;
        u32 cp = (u32)u0;
        if (u0 >= DOC_ENC_SURR_HI_MIN && u0 <= DOC_ENC_SURR_HI_MAX) {
            if (i + 1 < len) {
                u16 u1 = big_endian
                             ? (u16)(((u16)src[i] << DOC_ENC_UTF16_BYTE_SHIFT) | (u16)src[i + 1])
                             : (u16)((u16)src[i] | ((u16)src[i + 1] << DOC_ENC_UTF16_BYTE_SHIFT));
                if (u1 >= DOC_ENC_SURR_LO_MIN && u1 <= DOC_ENC_SURR_LO_MAX) {
                    cp = UTF8_MIN_4 + (((u32)(u0 - DOC_ENC_SURR_HI_MIN) << DOC_ENC_SURR_SHIFT) |
                                       (u32)(u1 - DOC_ENC_SURR_LO_MIN));
                    i += 2;
                } else {
                    cp = UTF8_REPLACEMENT;
                }
            } else {
                cp = UTF8_REPLACEMENT;
            }
        } else if (u0 >= DOC_ENC_SURR_LO_MIN && u0 <= DOC_ENC_SURR_LO_MAX) {
            cp = UTF8_REPLACEMENT;
        }
        u8 enc_tmp[UTF8_LEN_4];
        isize elen = utf8_encode(cp, enc_tmp);
        mem_copy(dst + out_n, enc_tmp, (usize)elen);
        out_n += (i64)elen;
    }
    *out_buf = dst;
    *out_len = out_n;
    *out_cap = cap;
    return 1;
}

static b32 doc_enc_decode_win1252_alloc(const u8 *src, i64 len,
                                        u8 **out_buf, i64 *out_len, i64 *out_cap) {
    *out_buf = 0;
    *out_len = 0;
    *out_cap = 0;
    if (!src || len <= 0) return 1;
    if (len > (i64)ISIZE_MAX / DOC_ENC_UTF16_MAX_EXP) return 0;
    i64 cap = len * DOC_ENC_UTF16_MAX_EXP;
    u8 *dst = (u8 *)os_mem_alloc((usize)cap);
    if (!dst) return 0;
    i64 out_n = 0;
    for (i64 i = 0; i < len; ++i) {
        u8 b = src[i];
        if (b < UTF8_ASCII_LIMIT) {
            dst[out_n++] = b;
        } else {
            u32 cp = (b < DOC_ENC_W1252_LATIN1_MIN)
                         ? (u32)kDocWin1252Table[b - DOC_ENC_W1252_MIN]
                         : (u32)b;
            u8 enc_tmp[UTF8_LEN_4];
            isize elen = utf8_encode(cp, enc_tmp);
            mem_copy(dst + out_n, enc_tmp, (usize)elen);
            out_n += (i64)elen;
        }
    }
    *out_buf = dst;
    *out_len = out_n;
    *out_cap = cap;
    return 1;
}

static b32 doc_enc_decode_to_utf8(NoteEncoding enc, const u8 *src, i64 len,
                                  u8 **out_buf, i64 *out_len, i64 *out_cap) {
    if (enc == NOTE_ENC_UTF16_LE) return doc_enc_decode_utf16_alloc(src, len, 0, out_buf, out_len, out_cap);
    if (enc == NOTE_ENC_UTF16_BE) return doc_enc_decode_utf16_alloc(src, len, 1, out_buf, out_len, out_cap);
    if (enc == NOTE_ENC_WIN1252) return doc_enc_decode_win1252_alloc(src, len, out_buf, out_len, out_cap);
    *out_buf = 0;
    *out_len = 0;
    *out_cap = 0;
    return 1;
}

static u8 doc_enc_cp_to_win1252(u32 cp) {
    if (cp < UTF8_ASCII_LIMIT) return (u8)cp;
    if (cp >= DOC_ENC_W1252_LATIN1_MIN && cp <= DOC_ENC_W1252_LATIN1_MAX) return (u8)cp;
    for (i32 i = 0; i < DOC_ENC_W1252_TBL_LEN; ++i) {
        if ((u32)kDocWin1252Table[i] == cp) return (u8)(DOC_ENC_W1252_MIN + (u32)i);
    }
    return (u8)DOC_ENC_W1252_FALLBACK;
}

/* ---- Load Helpers for Memory & File Open ---- */

static b32 doc_enc_load_decoded(NoteDoc *d, NoteEncoding enc, const u8 *payload, i64 payload_len) {
    u8 *utf8_buf = 0;
    i64 utf8_len = 0;
    i64 utf8_cap = 0;
    if (!doc_enc_decode_to_utf8(enc, payload, payload_len, &utf8_buf, &utf8_len, &utf8_cap)) return 0;
    os_mem_free(d->add_buf);
    d->add_buf = utf8_buf;
    d->add_len = utf8_len;
    d->add_cap = utf8_cap;
    d->encoding = enc;
    d->has_bom = doc_enc_has_bom(enc);
    d->is_binary = 0;
    d->eol = doc_detect_eol_buf(d->add_buf, utf8_len);
    if (!doc_build_chunk_pieces(d, NOTE_SRC_ADD, d->add_buf, 0, utf8_len)) {
        d->add_len = 0;
        return 0;
    }
    return 1;
}

static i64 doc_enc_forced_bom_len(NoteEncoding enc, const u8 *data, i64 size) {
    if (enc == NOTE_ENC_UTF8 || enc == NOTE_ENC_UTF8_BOM) {
        return doc_has_utf8_bom(data, size) ? DOC_UTF8_BOM_LEN : 0;
    }
    if (enc == NOTE_ENC_UTF16_LE) return doc_has_utf16_le_bom(data, size) ? DOC_ENC_BOM16_LEN : 0;
    if (enc == NOTE_ENC_UTF16_BE) return doc_has_utf16_be_bom(data, size) ? DOC_ENC_BOM16_LEN : 0;
    return 0;
}

void doc_set_text_mem_with_encoding(NoteDoc *d, Str bytes, NoteEncoding enc, b32 force_text) {
    if (!d) return;
    if (enc >= NOTE_ENC_COUNT) enc = NOTE_ENC_UTF8;
    doc_reset_buffers(d, 1);
    if (bytes.data && bytes.len > 0) {
        i64 bom_len = doc_enc_forced_bom_len(enc, bytes.data, (i64)bytes.len);
        const u8 *payload = bytes.data + bom_len;
        i64 payload_len = (i64)bytes.len - bom_len;
        if (enc == NOTE_ENC_UTF16_LE || enc == NOTE_ENC_UTF16_BE || enc == NOTE_ENC_WIN1252) {
            (void)doc_enc_load_decoded(d, enc, payload, payload_len);
        } else {
            d->encoding = enc;
            d->has_bom = doc_enc_has_bom(enc);
            d->is_binary = force_text ? 0 : doc_detect_binary(payload, payload_len);
            d->eol = doc_detect_eol_buf(payload, payload_len);
            if (payload_len > 0) {
                i64 add_off = doc_add_append(d, payload, payload_len);
                if (add_off >= 0 &&
                    !doc_build_chunk_pieces(d, NOTE_SRC_ADD, d->add_buf, add_off, add_off + payload_len)) {
                    d->add_len = 0;
                }
            }
        }
    } else {
        d->encoding = enc;
        d->has_bom = doc_enc_has_bom(enc);
    }
    doc_mark_clean(d);
}

void doc_set_text_mem(NoteDoc *d, Str text) {
    if (!d) return;
    doc_reset_buffers(d, 1);
    if (text.data && text.len > 0) {
        NoteEncoding enc = NOTE_ENC_UTF8;
        i64 bom_len = 0;
        b32 is_bin = 0;
        doc_enc_detect_auto(text.data, (i64)text.len, &enc, &bom_len, &is_bin);
        const u8 *payload = text.data + bom_len;
        i64 payload_len = (i64)text.len - bom_len;
        if (!is_bin && (enc == NOTE_ENC_UTF16_LE || enc == NOTE_ENC_UTF16_BE || enc == NOTE_ENC_WIN1252)) {
            (void)doc_enc_load_decoded(d, enc, payload, payload_len);
        } else {
            d->encoding = enc;
            d->has_bom = doc_enc_has_bom(enc);
            d->is_binary = is_bin;
            d->eol = doc_detect_eol_buf(payload, payload_len);
            if (payload_len > 0) {
                i64 add_off = doc_add_append(d, payload, payload_len);
                if (add_off >= 0 &&
                    !doc_build_chunk_pieces(d, NOTE_SRC_ADD, d->add_buf, add_off, add_off + payload_len)) {
                    d->add_len = 0;
                }
            }
        }
    }
    doc_mark_clean(d);
}

b32 doc_open_mem(NoteDoc *d, Str bytes) {
    if (!d) return 0;
    doc_set_text_mem(d, bytes);
    return 1;
}

static b32 doc_open_file_impl(NoteDoc *d, const char *path, b32 use_forced,
                              NoteEncoding forced_enc, b32 force_text,
                              char *err, isize err_cap) {
    if (!d || !path || !path[0]) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Invalid file path");
        return 0;
    }
    OS_FileMap fm = {0};
    if (!os_fs_mmap_ro(path, &fm)) {
        if (err && err_cap > 0) cstr_fmt(err, err_cap, "%s: %s", os_fs_err_str(os_fs_last_error()), path);
        return 0;
    }
    if (fm.size > 0) {
        os_fs_mmap_prefetch(&fm, 0, NOTE_PREFETCH_BYTES);
        if (fm.size > NOTE_PREFETCH_BYTES) {
            i64 tail = i64_max((i64)NOTE_PREFETCH_BYTES, fm.size - NOTE_PREFETCH_BYTES);
            os_fs_mmap_prefetch(&fm, tail, fm.size - tail);
        }
    }

    doc_reset_buffers(d, 1);
    NoteEncoding enc = NOTE_ENC_UTF8;
    i64 bom_len = 0;
    b32 is_bin = 0;
    if (use_forced) {
        enc = (forced_enc < NOTE_ENC_COUNT) ? forced_enc : NOTE_ENC_UTF8;
        bom_len = doc_enc_forced_bom_len(enc, fm.data, fm.size);
        is_bin = force_text ? 0 : doc_detect_binary(fm.data ? (fm.data + bom_len) : 0, fm.size - bom_len);
    } else {
        doc_enc_detect_auto(fm.data, fm.size, &enc, &bom_len, &is_bin);
    }

    if (!is_bin && (enc == NOTE_ENC_UTF16_LE || enc == NOTE_ENC_UTF16_BE || enc == NOTE_ENC_WIN1252)) {
        const u8 *payload = fm.data ? (fm.data + bom_len) : 0;
        b32 ok = doc_enc_load_decoded(d, enc, payload, fm.size - bom_len);
        os_fs_munmap(&fm);
        if (!ok) {
            doc_reset_buffers(d, 1);
            if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Out of memory decoding file");
            return 0;
        }
    } else {
        d->orig_map = fm;
        d->encoding = enc;
        d->has_bom = doc_enc_has_bom(enc);
        d->is_binary = is_bin;
        const u8 *head = fm.data ? (fm.data + bom_len) : 0;
        d->eol = doc_detect_eol_buf(head, fm.size - bom_len);
        if (!doc_build_chunk_pieces(d, NOTE_SRC_ORIG, fm.data, bom_len, fm.size)) {
            doc_reset_buffers(d, 1);
            if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Out of memory opening file");
            return 0;
        }
    }
    cstr_copy_cstr(d->orig_path, PATH_CAP, path);
    doc_mark_clean(d);
    return 1;
}

b32 doc_open_file(NoteDoc *d, const char *path, char *err, isize err_cap) {
    return doc_open_file_impl(d, path, 0, NOTE_ENC_UTF8, 0, err, err_cap);
}

b32 doc_open_file_with_encoding(NoteDoc *d, const char *path, NoteEncoding enc, b32 force_text,
                                char *err, isize err_cap) {
    return doc_open_file_impl(d, path, 1, enc, force_text, err, err_cap);
}

b32 doc_set_encoding(NoteDoc *d, NoteEncoding enc) {
    if (!d || enc >= NOTE_ENC_COUNT) return 0;
    b32 want_bom = doc_enc_has_bom(enc);
    if (d->encoding == enc && d->has_bom == want_bom) return 0;
    d->encoding = enc;
    d->has_bom = want_bom;
    d->edit_gen++;
    doc_refresh_dirty(d);
    return 1;
}

/* ---- Encoding-Aware Atomic Stream Save & Remap Helpers ---- */

typedef struct {
    OS_FileWriter *w;
    u8            *buf;
    isize          len;
    b32            ok;
} DocSaveStream;

static void doc_stream_flush(DocSaveStream *s) {
    if (!s->ok || s->len <= 0) return;
    if (!os_fs_writer_write(s->w, s->buf, s->len)) s->ok = 0;
    s->len = 0;
}

static void doc_stream_byte(DocSaveStream *s, u8 b) {
    if (!s->ok) return;
    if (s->len >= DOC_SAVE_CHUNK_BYTES) doc_stream_flush(s);
    if (s->ok) s->buf[s->len++] = b;
}

static void doc_stream_bytes(DocSaveStream *s, const u8 *src, i64 len) {
    if (!s->ok || len <= 0) return;
    if (s->len > 0) doc_stream_flush(s);
    i64 off = 0;
    while (off < len && s->ok) {
        isize chunk = (isize)i64_min(len - off, (i64)DOC_SAVE_CHUNK_BYTES);
        if (!os_fs_writer_write(s->w, src + off, chunk)) s->ok = 0;
        off += (i64)chunk;
    }
}

static void doc_stream_eol(DocSaveStream *s, NoteEol eol) {
    if (!s->ok) return;
    if (s->len + DOC_EOL_MAX_LEN > DOC_SAVE_CHUNK_BYTES) doc_stream_flush(s);
    if (!s->ok) return;
    if (eol == NOTE_EOL_CRLF) {
        s->buf[s->len++] = '\r';
        s->buf[s->len++] = '\n';
    } else if (eol == NOTE_EOL_CR) {
        s->buf[s->len++] = '\r';
    } else {
        s->buf[s->len++] = '\n';
    }
}

static void doc_stream_u16(DocSaveStream *s, u16 cu, b32 big_endian) {
    if (big_endian) {
        doc_stream_byte(s, (u8)(cu >> DOC_ENC_UTF16_BYTE_SHIFT));
        doc_stream_byte(s, (u8)(cu & DOC_ENC_UTF16_BYTE_MASK));
    } else {
        doc_stream_byte(s, (u8)(cu & DOC_ENC_UTF16_BYTE_MASK));
        doc_stream_byte(s, (u8)(cu >> DOC_ENC_UTF16_BYTE_SHIFT));
    }
}

static void doc_stream_cp(DocSaveStream *s, NoteEncoding enc, u32 cp) {
    if (enc == NOTE_ENC_UTF16_LE || enc == NOTE_ENC_UTF16_BE) {
        b32 be = (enc == NOTE_ENC_UTF16_BE) ? 1 : 0;
        if (cp > UTF8_MAX_CP || (cp >= UTF8_SURR_LO && cp <= UTF8_SURR_HI)) cp = UTF8_REPLACEMENT;
        if (cp < UTF8_MIN_4) {
            doc_stream_u16(s, (u16)cp, be);
        } else {
            u32 v = cp - UTF8_MIN_4;
            u16 hi = (u16)(DOC_ENC_SURR_HI_MIN + (v >> DOC_ENC_SURR_SHIFT));
            u16 lo = (u16)(DOC_ENC_SURR_LO_MIN + (v & DOC_ENC_SURR_MASK));
            doc_stream_u16(s, hi, be);
            doc_stream_u16(s, lo, be);
        }
    } else if (enc == NOTE_ENC_WIN1252) {
        doc_stream_byte(s, doc_enc_cp_to_win1252(cp));
    }
}

static void doc_stream_enc_eol(DocSaveStream *s, NoteEncoding enc, NoteEol eol) {
    if (eol == NOTE_EOL_CRLF) {
        doc_stream_cp(s, enc, (u32)'\r');
        doc_stream_cp(s, enc, (u32)'\n');
    } else if (eol == NOTE_EOL_CR) {
        doc_stream_cp(s, enc, (u32)'\r');
    } else {
        doc_stream_cp(s, enc, (u32)'\n');
    }
}

static i32 doc_enc_utf8_lead_len(u8 c) {
    if (c < UTF8_ASCII_LIMIT) return 1;
    if ((c & UTF8_LEAD2_MASK) == UTF8_LEAD2_TAG) return UTF8_LEN_2;
    if ((c & UTF8_LEAD3_MASK) == UTF8_LEAD3_TAG) return UTF8_LEN_3;
    if ((c & UTF8_LEAD4_MASK) == UTF8_LEAD4_TAG) return UTF8_LEN_4;
    return 1;
}

static void doc_enc_flush_cr(DocSaveStream *st, NoteEncoding enc, NoteEol eol,
                             b32 *io_pending_cr, b32 *io_eol_changed) {
    if (!*io_pending_cr) return;
    if (eol != NOTE_EOL_CR) *io_eol_changed = 1;
    doc_stream_enc_eol(st, enc, eol);
    *io_pending_cr = 0;
}

static void doc_enc_emit_cp_with_eol(DocSaveStream *st, NoteEncoding enc, NoteEol eol, u32 cp,
                                     b32 *io_pending_cr, b32 *io_eol_changed) {
    if (cp == (u32)'\r') {
        doc_enc_flush_cr(st, enc, eol, io_pending_cr, io_eol_changed);
        *io_pending_cr = 1;
    } else if (cp == (u32)'\n') {
        NoteEol orig_eol = *io_pending_cr ? NOTE_EOL_CRLF : NOTE_EOL_LF;
        if (eol != orig_eol) *io_eol_changed = 1;
        doc_stream_enc_eol(st, enc, eol);
        *io_pending_cr = 0;
    } else {
        doc_enc_flush_cr(st, enc, eol, io_pending_cr, io_eol_changed);
        doc_stream_cp(st, enc, cp);
    }
}

static void doc_enc_save_body(const NoteDoc *d, DocSaveStream *st, b32 *out_eol_changed) {
    NoteEncoding enc = d->encoding;
    b32 eol_changed = 0;

    if (!d->is_binary) {
        if (enc == NOTE_ENC_UTF8_BOM || (enc == NOTE_ENC_UTF8 && d->has_bom)) {
            doc_stream_byte(st, (u8)DOC_BOM_B0);
            doc_stream_byte(st, (u8)DOC_BOM_B1);
            doc_stream_byte(st, (u8)DOC_BOM_B2);
        } else if (enc == NOTE_ENC_UTF16_LE) {
            doc_stream_byte(st, (u8)DOC_ENC_BOM16_FF);
            doc_stream_byte(st, (u8)DOC_ENC_BOM16_FE);
        } else if (enc == NOTE_ENC_UTF16_BE) {
            doc_stream_byte(st, (u8)DOC_ENC_BOM16_FE);
            doc_stream_byte(st, (u8)DOC_ENC_BOM16_FF);
        }
    }

    if (d->is_binary) {
        for (i32 pi = 0; pi < d->piece_count && st->ok; ++pi) {
            const NotePiece *p = &d->pieces[pi];
            doc_stream_bytes(st, doc_piece_ptr(d, p), p->len);
        }
        *out_eol_changed = 0;
        return;
    }

    if (enc == NOTE_ENC_UTF8 || enc == NOTE_ENC_UTF8_BOM) {
        b32 pending_cr = 0;
        for (i32 pi = 0; pi < d->piece_count && st->ok; ++pi) {
            const NotePiece *p = &d->pieces[pi];
            const u8 *src = doc_piece_ptr(d, p);
            for (i64 k = 0; k < p->len && st->ok; ++k) {
                u8 b = src[k];
                if (b == '\r') {
                    if (pending_cr) {
                        if (d->eol != NOTE_EOL_CR) eol_changed = 1;
                        doc_stream_eol(st, d->eol);
                    }
                    pending_cr = 1;
                } else if (b == '\n') {
                    NoteEol orig_eol = pending_cr ? NOTE_EOL_CRLF : NOTE_EOL_LF;
                    if (d->eol != orig_eol) eol_changed = 1;
                    doc_stream_eol(st, d->eol);
                    pending_cr = 0;
                } else {
                    if (pending_cr) {
                        if (d->eol != NOTE_EOL_CR) eol_changed = 1;
                        doc_stream_eol(st, d->eol);
                        pending_cr = 0;
                    }
                    doc_stream_byte(st, b);
                }
            }
        }
        if (pending_cr) {
            if (d->eol != NOTE_EOL_CR) eol_changed = 1;
            doc_stream_eol(st, d->eol);
        }
        *out_eol_changed = eol_changed;
        return;
    }

    b32 pending_cr = 0;
    u8 carry[UTF8_LEN_4];
    i32 carry_len = 0;
    for (i32 pi = 0; pi < d->piece_count && st->ok; ++pi) {
        const NotePiece *p = &d->pieces[pi];
        const u8 *src = doc_piece_ptr(d, p);
        i64 k = 0;
        while (k < p->len && st->ok) {
            if (carry_len > 0) {
                while (carry_len < UTF8_LEN_4 && k < p->len) carry[carry_len++] = src[k++];
                i32 need = doc_enc_utf8_lead_len(carry[0]);
                if (carry_len < need) break;
                const u8 *cp_p = carry;
                u32 cp = utf8_next(&cp_p, carry + carry_len);
                i32 used = (i32)(cp_p - carry);
                carry_len -= used;
                if (carry_len > 0) mem_move(carry, carry + used, (usize)carry_len);
                doc_enc_emit_cp_with_eol(st, enc, d->eol, cp, &pending_cr, &eol_changed);
                continue;
            }
            u8 b = src[k];
            if (b < UTF8_ASCII_LIMIT) {
                k++;
                doc_enc_emit_cp_with_eol(st, enc, d->eol, (u32)b, &pending_cr, &eol_changed);
                continue;
            }
            i32 need = doc_enc_utf8_lead_len(b);
            if (k + (i64)need <= p->len) {
                const u8 *cp_p = src + k;
                u32 cp = utf8_next(&cp_p, src + p->len);
                k = (i64)(cp_p - src);
                doc_enc_emit_cp_with_eol(st, enc, d->eol, cp, &pending_cr, &eol_changed);
            } else {
                while (k < p->len && carry_len < UTF8_LEN_4) carry[carry_len++] = src[k++];
            }
        }
    }
    while (carry_len > 0 && st->ok) {
        const u8 *cp_p = carry;
        u32 cp = utf8_next(&cp_p, carry + carry_len);
        i32 used = (i32)(cp_p - carry);
        if (used <= 0) used = 1;
        carry_len -= used;
        if (carry_len > 0) mem_move(carry, carry + used, (usize)carry_len);
        doc_enc_emit_cp_with_eol(st, enc, d->eol, cp, &pending_cr, &eol_changed);
    }
    doc_enc_flush_cr(st, enc, d->eol, &pending_cr, &eol_changed);
    *out_eol_changed = eol_changed;
}

static b32 doc_enc_remap_saved(NoteDoc *d, OS_FileMap *new_map, OS_FileMap *old_map) {
    if (!d->is_binary && (d->encoding == NOTE_ENC_UTF16_LE || d->encoding == NOTE_ENC_UTF16_BE ||
                          d->encoding == NOTE_ENC_WIN1252)) {
        i64 bom_len = doc_enc_forced_bom_len(d->encoding, new_map->data, new_map->size);
        const u8 *payload = new_map->data ? (new_map->data + bom_len) : 0;
        u8 *utf8_buf = 0;
        i64 utf8_len = 0;
        i64 utf8_cap = 0;
        if (!doc_enc_decode_to_utf8(d->encoding, payload, new_map->size - bom_len,
                                    &utf8_buf, &utf8_len, &utf8_cap)) {
            os_fs_munmap(new_map);
            return 0;
        }
        os_fs_munmap(new_map);
        u8 *prev_add = d->add_buf;
        i64 prev_len = d->add_len;
        i64 prev_cap = d->add_cap;
        d->add_buf = utf8_buf;
        d->add_len = utf8_len;
        d->add_cap = utf8_cap;
        if (!doc_build_chunk_pieces(d, NOTE_SRC_ADD, d->add_buf, 0, utf8_len)) {
            os_mem_free(utf8_buf);
            d->add_buf = prev_add;
            d->add_len = prev_len;
            d->add_cap = prev_cap;
            return 0;
        }
        os_mem_free(prev_add);
        os_fs_munmap(old_map);
        d->orig_map = (OS_FileMap){0};
        return 1;
    }

    d->orig_map = *new_map;
    i64 start_off = (!d->is_binary && d->has_bom && doc_has_utf8_bom(new_map->data, new_map->size))
                        ? DOC_UTF8_BOM_LEN : 0;
    if (!doc_build_chunk_pieces(d, NOTE_SRC_ORIG, new_map->data, start_off, new_map->size)) {
        os_fs_munmap(&d->orig_map);
        d->orig_map = *old_map;
        return 0;
    }
    os_fs_munmap(old_map);
    d->add_len = 0;
    return 1;
}
