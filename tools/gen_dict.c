/*
 * tools/gen_dict.c — Front-Coded & Zlib-Compressed Offline English Dictionary Codegen.
 *
 * Reads assets/dict/en_core.txt (sorted lowercase word list), front-codes words into a
 * compact NDS1 binary stream ([u8 prefix_len][u8 suffix_len][suffix bytes]), compresses
 * via a self-contained multi-block LZ77 + Huffman RFC 1950 zlib encoder, self-verifies
 * round-trip decompression via base/base_inflate.h, and emits gen/spell_dict_blob.h.
 *
 * Usage: build/tools/gen_dict [assets/dict/en_core.txt] [gen/spell_dict_blob.h]
 */

#include "base/nob.h"
#include "tools/tool_zlib.h"

enum {
    GD_MAGIC        = 0x3153444Eu, /* "NDS1" */
    GD_HDR_BYTES    = 12,
    GD_MAX_WORD_LEN = 63,
    GD_MAX_WORDS    = 200000,
    GD_BLOCK_TOKS   = 65536,
    GD_OUT_HDR_CAP  = 2 * 1024 * 1024,
};

typedef struct {
    u32 off;
    u16 len;
} DictWord;

/* ---- Little-Endian Helpers ---- */

static void gd_put_u32_le(u8 *p, u32 v) {
    p[0] = (u8)(v & 0xFFu);
    p[1] = (u8)((v >> 8u) & 0xFFu);
    p[2] = (u8)((v >> 16u) & 0xFFu);
    p[3] = (u8)((v >> 24u) & 0xFFu);
}

static u32 gd_get_u32_le(const u8 *p) {
    return (u32)p[0] | ((u32)p[1] << 8u) | ((u32)p[2] << 16u) | ((u32)p[3] << 24u);
}

/* ---- Word List Parser & NDS1 Front-Coding Encoder ---- */

static i32 gd_parse_words(const u8 *src, isize len, DictWord *out_words, i32 max_words) {
    i32 count = 0;
    isize p = (len >= 3 && src[0] == 0xEFu && src[1] == 0xBBu && src[2] == 0xBFu) ? 3 : 0;
    while (p < len && count < max_words) {
        while (p < len && (src[p] == '\n' || src[p] == '\r' || src[p] == ' ' || src[p] == '\t')) p++;
        if (p >= len) break;
        isize start = p;
        while (p < len && src[p] != '\n' && src[p] != '\r') p++;
        isize end = p;
        while (end > start && (src[end - 1] == ' ' || src[end - 1] == '\t')) end--;
        isize wlen = end - start;
        if (wlen <= 0 || wlen > GD_MAX_WORD_LEN) continue;
        if (count > 0) {
            DictWord prev = out_words[count - 1];
            Str sp = str_make(src + prev.off, (isize)prev.len);
            Str sc = str_make(src + start, wlen);
            if (str_eq(sp, sc)) continue;
            isize mn = isize_min(sp.len, sc.len);
            i32 cmp = 0;
            for (isize k = 0; k < mn; ++k) {
                if (sp.data[k] != sc.data[k]) {
                    cmp = (i32)sp.data[k] - (i32)sc.data[k];
                    break;
                }
            }
            if (cmp == 0) cmp = (sp.len < sc.len) ? -1 : 1;
            if (cmp > 0) {
                nob_err("gen_dict: word list not sorted at index %d ('%.*s' > '%.*s')\n",
                        count, (int)sp.len, sp.cdata, (int)sc.len, sc.cdata);
                return -1;
            }
        }
        out_words[count++] = (DictWord){ (u32)start, (u16)wlen };
    }
    return count;
}

static u8 *gd_build_nds1(const u8 *src, const DictWord *words, i32 count, isize *out_len) {
    isize cap = GD_HDR_BYTES + (isize)count * 16 + 4096;
    u8 *buf = (u8 *)os_mem_alloc((usize)cap);
    isize pos = GD_HDR_BYTES;
    const u8 *prev_ptr = 0;
    isize prev_len = 0;

    for (i32 i = 0; i < count; ++i) {
        const u8 *cur_ptr = src + words[i].off;
        isize cur_len = (isize)words[i].len;
        isize pfx = 0;
        if (prev_ptr) {
            isize lim = isize_min(prev_len, cur_len);
            while (pfx < lim && pfx < 255 && prev_ptr[pfx] == cur_ptr[pfx]) pfx++;
        }
        isize sfx = cur_len - pfx;
        if (pos + 2 + sfx > cap) {
            cap = cap * 2 + sfx + 4096;
            buf = (u8 *)os_mem_realloc(buf, (usize)cap);
        }
        buf[pos++] = (u8)pfx;
        buf[pos++] = (u8)sfx;
        if (sfx > 0) {
            mem_copy(buf + pos, cur_ptr + pfx, (usize)sfx);
            pos += sfx;
        }
        prev_ptr = cur_ptr;
        prev_len = cur_len;
    }

    u32 stream_bytes = (u32)(pos - GD_HDR_BYTES);
    gd_put_u32_le(buf + 0, GD_MAGIC);
    gd_put_u32_le(buf + 4, (u32)count);
    gd_put_u32_le(buf + 8, stream_bytes);
    *out_len = pos;
    return buf;
}

/* ---- Round-Trip Self-Verification & Header Emitter ---- */

static b32 gd_self_verify(const u8 *txt, const DictWord *words, i32 word_count,
                          const u8 *raw, isize raw_len, const u8 *zbuf, isize zlen) {
    Arena va = arena_create(isize_max(KB(256), raw_len * 2 + KB(128)));
    u8 *dec = arena_push_raw(&va, u8, raw_len);
    isize got = zlib_decompress(zbuf, zlen, dec, raw_len, &va);
    if (got != raw_len || !mem_eq(dec, raw, (usize)raw_len)) {
        nob_err("gen_dict: zlib round-trip failed (got=%lld, want=%lld)\n", (i64)got, (i64)raw_len);
        arena_destroy(&va);
        return 0;
    }
    if (got < GD_HDR_BYTES || gd_get_u32_le(dec) != GD_MAGIC) {
        nob_err("gen_dict: invalid NDS1 header\n");
        arena_destroy(&va);
        return 0;
    }
    u32 dec_words = gd_get_u32_le(dec + 4);
    u32 stream_bytes = gd_get_u32_le(dec + 8);
    if ((i32)dec_words != word_count || (isize)stream_bytes != raw_len - GD_HDR_BYTES) {
        nob_err("gen_dict: NDS1 metadata mismatch (words=%u vs %d)\n", dec_words, word_count);
        arena_destroy(&va);
        return 0;
    }
    char cur[GD_MAX_WORD_LEN + 2];
    isize cur_len = 0;
    isize p = GD_HDR_BYTES;
    for (i32 i = 0; i < word_count; ++i) {
        if (p + 2 > raw_len) {
            nob_err("gen_dict: truncated stream at word %d\n", i);
            arena_destroy(&va);
            return 0;
        }
        isize pfx = (isize)dec[p++];
        isize sfx = (isize)dec[p++];
        if (pfx > cur_len || pfx + sfx > GD_MAX_WORD_LEN || p + sfx > raw_len) {
            nob_err("gen_dict: corrupt front-code at word %d\n", i);
            arena_destroy(&va);
            return 0;
        }
        if (sfx > 0) mem_copy(cur + pfx, dec + p, (usize)sfx);
        p += sfx;
        cur_len = pfx + sfx;
        Str expected = str_make(txt + words[i].off, (isize)words[i].len);
        if (!str_eq(str_make(cur, cur_len), expected)) {
            nob_err("gen_dict: decoded word mismatch at %d\n", i);
            arena_destroy(&va);
            return 0;
        }
    }
    if (p != raw_len) {
        nob_err("gen_dict: trailing bytes in NDS1 stream (%lld vs %lld)\n", (i64)p, (i64)raw_len);
        arena_destroy(&va);
        return 0;
    }
    arena_destroy(&va);
    return 1;
}

static b32 gd_write_header(const char *in_path, const char *out_path,
                           i32 word_count, isize raw_len, const u8 *zbuf, isize zlen) {
    char *buf = (char *)os_mem_alloc(GD_OUT_HDR_CAP);
    StrBuf sb = sb_from_buf(buf, GD_OUT_HDR_CAP);
    sb_fmt(&sb, "#pragma once\n\n/* AUTO-GENERATED by tools/gen_dict.c from %s — DO NOT EDIT. */\n\n", in_path);
    sb_cstr(&sb, "#include \"base/base.h\"\n\n");
    sb_fmt(&sb, "enum {\n"
                "    NOTE_SPELL_DICT_WORDS    = %d,\n"
                "    NOTE_SPELL_DICT_RAW_LEN  = %lld,\n"
                "    NOTE_SPELL_DICT_ZLIB_LEN = %lld,\n"
                "};\n\n",
           word_count, (i64)raw_len, (i64)zlen);
    tool_emit_u8_array_sz(&sb, "kNoteSpellDictZlib", "NOTE_SPELL_DICT_ZLIB_LEN", zbuf, zlen);
    b32 ok = (sb.len > 0 && sb.len < GD_OUT_HDR_CAP - 1) && nob_write_file(out_path, buf, sb.len);
    os_mem_free(buf);
    return ok;
}

int main(int argc, char **argv) {
    const char *in_path  = (argc >= 2 && argv[1][0]) ? argv[1] : "assets/dict/en_core.txt";
    const char *out_path = (argc >= 3 && argv[2][0]) ? argv[2] : "gen/spell_dict_blob.h";

    isize txt_len = 0;
    char *txt = nob_read_file(in_path, &txt_len);
    if (!txt || txt_len <= 0) {
        nob_err("gen_dict: failed to read %s\n", in_path);
        os_mem_free(txt);
        return 1;
    }

    DictWord *words = (DictWord *)os_mem_alloc((usize)GD_MAX_WORDS * sizeof(DictWord));
    i32 word_count = gd_parse_words((const u8 *)txt, txt_len, words, GD_MAX_WORDS);
    if (word_count <= 0) {
        nob_err("gen_dict: no valid words in %s\n", in_path);
        os_mem_free(words);
        os_mem_free(txt);
        return 1;
    }

    isize nds_len = 0;
    u8 *nds_buf = gd_build_nds1((const u8 *)txt, words, word_count, &nds_len);
    isize zlen = 0;
    u8 *zbuf = tool_zlib_encode_and_verify_ex(nds_buf, nds_len, GD_BLOCK_TOKS, &zlen);

    b32 ok = zbuf && zlen > 0 &&
             gd_self_verify((const u8 *)txt, words, word_count, nds_buf, nds_len, zbuf, zlen);
    if (ok && !gd_write_header(in_path, out_path, word_count, nds_len, zbuf, zlen)) {
        nob_err("gen_dict: failed to write %s\n", out_path);
        ok = 0;
    }
    if (ok) {
        f64 pct = (txt_len > 0) ? (100.0 * (f64)zlen / (f64)txt_len) : 100.0;
        nob_print("[GEN] %s (%d words, txt=%lld -> nds1=%lld -> zlib=%lld bytes [%.1f KB], %.1f%% of txt)\n",
                  out_path, word_count, (i64)txt_len, (i64)nds_len, (i64)zlen,
                  (f64)zlen / 1024.0, pct);
    }

    os_mem_free(zbuf);
    os_mem_free(nds_buf);
    os_mem_free(words);
    os_mem_free(txt);
    return ok ? 0 : 1;
}
