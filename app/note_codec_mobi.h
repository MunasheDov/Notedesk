#pragma once

/*
 * app/note_codec_mobi.h — Pure-C11 MOBI / PRC / AZW E-Book Reader (PalmDB + PalmDOC LZ77).
 *
 * Parses the PalmDB container header and record table, validates Record 0 PalmDOC + optional
 * MOBI headers, rejects DRM-encrypted and HUFF/CDIC books with clear plain-English messages,
 * strips MOBI trailing record data flags, decompresses uncompressed and PalmDOC LZ77 text
 * records (capped at 32 MB), converts CP1252 to UTF-8 when needed, and converts HTML/text
 * to clean Markdown via note_html_to_markdown().
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_xml.h"
#include "app/note_codec.h"

enum {
    MOBI_MAX_IMPORT_BYTES  = 64 * 1024 * 1024,
    MOBI_MAX_OUT_BYTES     = 32 * 1024 * 1024,
    MOBI_PREVIEW_READ_CAP  = 8 * 1024 * 1024,
    MOBI_PREVIEW_OUT_CAP   = 4096,
    MOBI_PDB_HDR_LEN       = 78,
    MOBI_PDB_NAME_CAP      = 32,
    MOBI_PDB_TYPE_OFF      = 60,
    MOBI_PDB_TYPE_LEN      = 8,
    MOBI_PDB_NREC_OFF      = 76,
    MOBI_REC_INFO_LEN      = 8,
    MOBI_PDOC_HDR_LEN      = 16,
    MOBI_PDOC_COMP_OFF     = 0,
    MOBI_PDOC_TEXT_LEN_OFF = 4,
    MOBI_PDOC_NREC_OFF     = 8,
    MOBI_PDOC_ENC_OFF      = 12,
    MOBI_COMP_NONE         = 1,
    MOBI_COMP_PALMDOC      = 2,
    MOBI_COMP_HUFFCDIC     = 17480,
    MOBI_HDR_OFF           = 16,
    MOBI_HDR_MAGIC_LEN     = 4,
    MOBI_HDR_LEN_OFF       = 20,
    MOBI_HDR_ENC_OFF       = 28,
    MOBI_HDR_TITLE_OFF_OFF = 84,
    MOBI_HDR_TITLE_LEN_OFF = 88,
    MOBI_HDR_MIN_EXTRA_OFF = 244,
    MOBI_HDR_EXTRA_FLG_OFF = 242,
    MOBI_ENC_CP1252        = 1252,
    MOBI_ENC_UTF8          = 65001,
    MOBI_LZ_LIT_COPY_MAX   = 0x08u,
    MOBI_LZ_ASCII_MAX      = 0x7Fu,
    MOBI_LZ_PAIR_MAX       = 0xBFu,
    MOBI_LZ_SPACE_XOR      = 0x80u,
    MOBI_LZ_DIST_SHIFT     = 3,
    MOBI_LZ_DIST_MASK      = 0x07FFu,
    MOBI_LZ_LEN_MASK       = 0x07u,
    MOBI_LZ_LEN_BASE       = 3,
    MOBI_SHIFT_8           = 8,
    MOBI_SHIFT_16          = 16,
    MOBI_SHIFT_24          = 24,
    MOBI_TWO               = 2,
    MOBI_THREE             = 3,
    MOBI_TRAIL_VAR_BITS    = 7,
    MOBI_TRAIL_VAR_MASK    = 0x7Fu,
    MOBI_TRAIL_VAR_STOP    = 0x80u,
    MOBI_TRAIL_MULTIB_MASK = 0x03u,
    MOBI_TRAIL_MAX_BITS    = 15,
    MOBI_CP1252_LO         = 0x80u,
    MOBI_CP1252_HI         = 0x9Fu,
    MOBI_CP1252_COUNT      = 32,
};

static const u16 kMobiCp1252[MOBI_CP1252_COUNT] = {
    0x20ACu, 0xFFFDu, 0x201Au, 0x0192u, 0x201Eu, 0x2026u, 0x2020u, 0x2021u,
    0x02C6u, 0x2030u, 0x0160u, 0x2039u, 0x0152u, 0xFFFDu, 0x017Du, 0xFFFDu,
    0xFFFDu, 0x2018u, 0x2019u, 0x201Cu, 0x201Du, 0x2022u, 0x2013u, 0x2014u,
    0x02DCu, 0x2122u, 0x0161u, 0x203Au, 0x0153u, 0xFFFDu, 0x017Eu, 0x0178u,
};

static inline u16 mobi_rd16_be(const u8 *p) {
    return (u16)(((u32)p[0] << MOBI_SHIFT_8) | (u32)p[1]);
}

static inline u32 mobi_rd32_be(const u8 *p) {
    return ((u32)p[0] << MOBI_SHIFT_24) | ((u32)p[1] << MOBI_SHIFT_16) |
           ((u32)p[MOBI_TWO] << MOBI_SHIFT_8) | (u32)p[MOBI_THREE];
}

static inline b32 mobi_has_palmdb_sig(Str head) {
    if (head.len < MOBI_PDB_HDR_LEN) return 0;
    const u8 *tc = head.data + MOBI_PDB_TYPE_OFF;
    b32 sig_ok = mem_eq(tc, "BOOKMOBI", MOBI_PDB_TYPE_LEN) ||
                 mem_eq(tc, "TEXtREAd", MOBI_PDB_TYPE_LEN);
    if (!sig_ok) return 0;
    return mobi_rd16_be(head.data + MOBI_PDB_NREC_OFF) >= 1u;
}

static isize mobi_strip_extra_trailing(const u8 *rec, isize rec_len, u16 extra_flags) {
    isize len = rec_len;
    if (extra_flags == 0u || len <= 0) return len;
    for (i32 bit = MOBI_TRAIL_MAX_BITS; bit >= 1; --bit) {
        if ((extra_flags & (u16)(1u << (u32)bit)) == 0u) continue;
        u32 sz = 0u;
        u32 shift = 0u;
        isize pos = len - 1;
        while (pos >= 0 && shift <= MOBI_SHIFT_24) {
            u8 b = rec[pos--];
            sz |= (u32)(b & MOBI_TRAIL_VAR_MASK) << shift;
            shift += MOBI_TRAIL_VAR_BITS;
            if ((b & MOBI_TRAIL_VAR_STOP) != 0u) break;
        }
        if ((isize)sz > 0 && (isize)sz <= len) len -= (isize)sz;
    }
    if ((extra_flags & 1u) != 0u && len > 0) {
        isize overlap = (isize)(rec[len - 1] & MOBI_TRAIL_MULTIB_MASK) + 1;
        if (overlap <= len) len -= overlap;
    }
    return len;
}

static b32 mobi_lz77_decompress_rec(const u8 *src, isize src_len, XmlBuf *dst,
                                    isize max_out_bytes, b32 *out_capped) {
    isize p = 0;
    while (p < src_len) {
        if (max_out_bytes > 0 && dst->len >= max_out_bytes) {
            if (out_capped) *out_capped = 1;
            return 1;
        }
        u8 b = src[p++];
        if (b == 0u || (b > MOBI_LZ_LIT_COPY_MAX && b <= MOBI_LZ_ASCII_MAX)) {
            if (!xml_buf_append_raw(dst, str_make(&b, 1))) return 0;
        } else if (b <= MOBI_LZ_LIT_COPY_MAX) {
            isize n = isize_min((isize)b, src_len - p);
            if (max_out_bytes > 0 && dst->len + n > max_out_bytes) {
                n = max_out_bytes - dst->len;
                if (out_capped) *out_capped = 1;
            }
            if (n > 0 && !xml_buf_append_raw(dst, str_make(src + p, n))) return 0;
            p += (isize)b;
        } else if (b <= MOBI_LZ_PAIR_MAX) {
            if (p >= src_len) break;
            u32 pair = ((u32)b << MOBI_SHIFT_8) | (u32)src[p++];
            isize dist = (isize)((pair >> MOBI_LZ_DIST_SHIFT) & MOBI_LZ_DIST_MASK);
            isize mlen = (isize)((pair & MOBI_LZ_LEN_MASK) + MOBI_LZ_LEN_BASE);
            if (dist <= 0 || dist > dst->len) continue;
            for (isize k = 0; k < mlen; ++k) {
                if (max_out_bytes > 0 && dst->len >= max_out_bytes) {
                    if (out_capped) *out_capped = 1;
                    return 1;
                }
                u8 ch = dst->data[dst->len - dist];
                if (!xml_buf_append_raw(dst, str_make(&ch, 1))) return 0;
            }
        } else {
            u8 pair_out[MOBI_TWO];
            pair_out[0] = (u8)' ';
            pair_out[1] = (u8)(b ^ MOBI_LZ_SPACE_XOR);
            isize n = (max_out_bytes > 0 && dst->len + MOBI_TWO > max_out_bytes)
                      ? (max_out_bytes - dst->len) : (isize)MOBI_TWO;
            if (n > 0 && !xml_buf_append_raw(dst, str_make(pair_out, n))) return 0;
        }
    }
    return 1;
}

static Str mobi_cp1252_to_utf8(Arena *a, Str raw, isize max_out_bytes) {
    XmlBuf ub;
    mem_zero(&ub, sizeof(ub));
    for (isize i = 0; i < raw.len; ++i) {
        if (max_out_bytes > 0 && ub.len >= max_out_bytes) break;
        u8 b = raw.data[i];
        if (b < MOBI_CP1252_LO) {
            if (!xml_buf_append_raw(&ub, str_make(&b, 1))) break;
        } else {
            u32 cp = (b <= MOBI_CP1252_HI) ? (u32)kMobiCp1252[b - MOBI_CP1252_LO] : (u32)b;
            u8 enc[UTF8_LEN_4];
            isize en = utf8_encode(cp, enc);
            if (!xml_buf_append_raw(&ub, str_make(enc, en))) break;
        }
    }
    Str res = (ub.len > 0) ? str_clone(a, str_make(ub.data, ub.len)) : STR_EMPTY;
    xml_buf_free(&ub);
    return res;
}

static b32 mobi_looks_like_html(Str s) {
    return str_contains_nocase(s, STR("<html")) || str_contains_nocase(s, STR("<body")) ||
           str_contains_nocase(s, STR("<p")) || str_contains_nocase(s, STR("<div")) ||
           str_contains_nocase(s, STR("<br")) || str_contains_nocase(s, STR("<h1")) ||
           str_contains_nocase(s, STR("<mbp:"));
}

static Str mobi_clean_plain_text(Arena *a, Str s) {
    u8 *dst = arena_push_raw(a, u8, s.len + 1);
    isize n = 0;
    for (isize i = 0; i < s.len; ++i) {
        u8 c = s.data[i];
        if (c == 0u) continue;
        if (c == '\r') {
            if (i + 1 < s.len && s.data[i + 1] == '\n') continue;
            dst[n++] = '\n';
        } else {
            dst[n++] = c;
        }
    }
    dst[n] = 0u;
    return str_make(dst, n);
}

static b32 mobi_extract_markdown(Arena *scratch, Str raw, isize max_out_bytes,
                                 Str *out_md, b32 *out_capped, char *err, isize err_cap) {
    if (out_md) *out_md = STR_EMPTY;
    if (out_capped) *out_capped = 0;
    if (!scratch || !raw.data || raw.len < MOBI_PDB_HDR_LEN || !out_md) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Invalid MOBI file");
        return 0;
    }

    u16 num_recs = mobi_rd16_be(raw.data + MOBI_PDB_NREC_OFF);
    isize rec_tbl_end = (isize)MOBI_PDB_HDR_LEN + (isize)num_recs * (isize)MOBI_REC_INFO_LEN;
    if (num_recs == 0u || rec_tbl_end > raw.len) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Corrupt MOBI record table");
        return 0;
    }

    u32 rec0_off = mobi_rd32_be(raw.data + MOBI_PDB_HDR_LEN);
    u32 rec0_end = (num_recs > 1u)
                   ? mobi_rd32_be(raw.data + MOBI_PDB_HDR_LEN + MOBI_REC_INFO_LEN)
                   : (u32)raw.len;
    if ((isize)rec0_off >= raw.len || (isize)rec0_end > raw.len || rec0_end <= rec0_off ||
        (isize)(rec0_end - rec0_off) < MOBI_PDOC_HDR_LEN) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Invalid MOBI Record 0 header");
        return 0;
    }

    const u8 *r0 = raw.data + rec0_off;
    isize r0_len = (isize)(rec0_end - rec0_off);
    u16 compression = mobi_rd16_be(r0 + MOBI_PDOC_COMP_OFF);
    u32 text_length = mobi_rd32_be(r0 + MOBI_PDOC_TEXT_LEN_OFF);
    u16 text_recs = mobi_rd16_be(r0 + MOBI_PDOC_NREC_OFF);
    u16 encryption = mobi_rd16_be(r0 + MOBI_PDOC_ENC_OFF);

    if (encryption != 0u) {
        if (err && err_cap > 0) {
            cstr_copy_cstr(err, err_cap, "This e-book has DRM protection and cannot be read.");
        }
        return 0;
    }
    if (compression == (u16)MOBI_COMP_HUFFCDIC ||
        (compression != (u16)MOBI_COMP_NONE && compression != (u16)MOBI_COMP_PALMDOC)) {
        if (err && err_cap > 0) {
            cstr_copy_cstr(err, err_cap, "This compressed MOBI format is not supported.");
        }
        return 0;
    }

    u32 encoding = MOBI_ENC_CP1252;
    u16 extra_flags = 0u;
    Str title = STR_EMPTY;
    if (r0_len >= MOBI_HDR_OFF + MOBI_HDR_MAGIC_LEN + MOBI_HDR_MAGIC_LEN &&
        mem_eq(r0 + MOBI_HDR_OFF, "MOBI", MOBI_HDR_MAGIC_LEN)) {
        u32 mhdr_len = mobi_rd32_be(r0 + MOBI_HDR_LEN_OFF);
        if (r0_len >= MOBI_HDR_ENC_OFF + MOBI_HDR_MAGIC_LEN) {
            encoding = mobi_rd32_be(r0 + MOBI_HDR_ENC_OFF);
        }
        if (r0_len >= MOBI_HDR_TITLE_LEN_OFF + MOBI_HDR_MAGIC_LEN) {
            u32 toff = mobi_rd32_be(r0 + MOBI_HDR_TITLE_OFF_OFF);
            u32 tlen = mobi_rd32_be(r0 + MOBI_HDR_TITLE_LEN_OFF);
            if (tlen > 0u && (isize)toff < r0_len && (isize)tlen <= r0_len - (isize)toff) {
                title = str_trim(str_make(r0 + toff, (isize)tlen));
            }
        }
        if (mhdr_len >= (u32)(MOBI_HDR_MIN_EXTRA_OFF - MOBI_HDR_OFF) &&
            r0_len >= MOBI_HDR_MIN_EXTRA_OFF) {
            extra_flags = mobi_rd16_be(r0 + MOBI_HDR_EXTRA_FLG_OFF);
        }
    }
    if (title.len == 0) {
        isize nlen = 0;
        while (nlen < MOBI_PDB_NAME_CAP && raw.data[nlen] != 0u) nlen++;
        title = str_trim(str_make(raw.data, nlen));
    }

    isize limit = (max_out_bytes > 0) ? max_out_bytes : MOBI_MAX_OUT_BYTES;
    if (text_length > 0u && (isize)text_length < limit) limit = (isize)text_length;

    XmlBuf raw_text;
    mem_zero(&raw_text, sizeof(raw_text));
    b32 capped = 0;
    i32 max_rec = (i32)text_recs;
    if (max_rec >= (i32)num_recs) max_rec = (i32)num_recs - 1;

    for (i32 i = 1; i <= max_rec && !capped; ++i) {
        u32 roff = mobi_rd32_be(raw.data + MOBI_PDB_HDR_LEN + i * MOBI_REC_INFO_LEN);
        u32 rend = (i + 1 < (i32)num_recs)
                   ? mobi_rd32_be(raw.data + MOBI_PDB_HDR_LEN + (i + 1) * MOBI_REC_INFO_LEN)
                   : (u32)raw.len;
        if ((isize)roff >= raw.len || (isize)rend > raw.len || rend <= roff) continue;
        isize rlen = mobi_strip_extra_trailing(raw.data + roff, (isize)(rend - roff), extra_flags);
        if (rlen <= 0) continue;

        if (compression == (u16)MOBI_COMP_NONE) {
            isize take = rlen;
            if (raw_text.len + take > limit) {
                take = limit - raw_text.len;
                capped = 1;
            }
            if (take > 0 && !xml_buf_append_raw(&raw_text, str_make(raw.data + roff, take))) {
                xml_buf_free(&raw_text);
                if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Out of memory decoding MOBI");
                return 0;
            }
        } else {
            if (!mobi_lz77_decompress_rec(raw.data + roff, rlen, &raw_text, limit, &capped)) {
                xml_buf_free(&raw_text);
                if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Out of memory decoding MOBI");
                return 0;
            }
        }
    }

    Str decoded = (raw_text.len > 0) ? str_make(raw_text.data, raw_text.len) : STR_EMPTY;
    Str utf8_src = (encoding == (u32)MOBI_ENC_UTF8)
                   ? str_clone(scratch, decoded)
                   : mobi_cp1252_to_utf8(scratch, decoded, limit);
    xml_buf_free(&raw_text);

    if (encoding != (u32)MOBI_ENC_UTF8 && title.len > 0) {
        title = mobi_cp1252_to_utf8(scratch, title, MOBI_PDB_NAME_CAP * MOBI_THREE);
    }

    Str body_md = STR_EMPTY;
    if (utf8_src.len > 0) {
        if (mobi_looks_like_html(utf8_src)) {
            if (!note_html_to_markdown(scratch, utf8_src, &body_md)) {
                body_md = mobi_clean_plain_text(scratch, utf8_src);
            }
        } else {
            body_md = mobi_clean_plain_text(scratch, utf8_src);
        }
    }

    if (title.len > 0 && !str_starts_with(str_trim(body_md), STR("# "))) {
        XmlBuf out;
        mem_zero(&out, sizeof(out));
        (void)xml_buf_append_cstr(&out, "# ");
        (void)xml_buf_append_raw(&out, title);
        (void)xml_buf_append_cstr(&out, "\n\n");
        if (body_md.len > 0) (void)xml_buf_append_raw(&out, body_md);
        *out_md = (out.len > 0) ? str_clone(scratch, str_make(out.data, out.len)) : STR_EMPTY;
        xml_buf_free(&out);
    } else {
        *out_md = body_md;
    }

    if (out_capped) *out_capped = capped;
    return 1;
}

static b32 codec_mobi_probe(const char *path, Str head_bytes) {
    (void)path;
    return mobi_has_palmdb_sig(head_bytes);
}

static b32 codec_mobi_probe_meta(const char *path, Str head_bytes, NoteCodecMeta *out_meta) {
    (void)head_bytes;
    if (!path || !out_meta) return 0;
    NoteCodecFileView fv = {0};
    if (!note_codec_read_bounded_preview_file(path, MOBI_MAX_IMPORT_BYTES, MOBI_PREVIEW_READ_CAP, &fv)) {
        return 0;
    }
    ArenaTemp scratch = scratch_begin(0, 0);
    Str md = STR_EMPTY;
    b32 capped = 0;
    b32 ok = mobi_extract_markdown(scratch.arena, fv.bytes, MOBI_PREVIEW_OUT_CAP, &md, &capped, 0, 0);
    if (ok) note_codec_format_preview_from_str(STR("MOBI"), md, out_meta, capped);
    scratch_end(scratch);
    note_codec_close_preview_file(&fv);
    return ok;
}

static b32 codec_mobi_import(NoteCodecImportCtx *ctx) {
    if (!ctx || !ctx->scratch || !ctx->doc) return 0;
    Str md = STR_EMPTY;
    if (!mobi_extract_markdown(ctx->scratch, ctx->raw_bytes, MOBI_MAX_OUT_BYTES,
                               &md, 0, ctx->err, ctx->err_cap)) {
        return 0;
    }
    doc_set_text_mem(ctx->doc, md);
    ctx->out_lang = SYN_LANG_MARKDOWN;
    ctx->out_view = VIEW_MD_HYBRID;
    ctx->out_paper_a4 = 0;
    ctx->out_margin_l_in = 1.0f;
    ctx->out_margin_r_in = 1.0f;
    return 1;
}
