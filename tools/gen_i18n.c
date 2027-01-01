/*
 * tools/gen_i18n.c — Binary i18n Catalog & Zlib Blob Codegen (Pure C11, zero external deps).
 *
 * Reads assets/i18n/translations.csv (RFC 4180), validates UTF-8, unique keys, and placeholder
 * parity ({0}..{9}), builds the packed NDI2 binary catalog with FNV-1a lookup hash table,
 * compresses it with a self-contained LZ77 + Dynamic/Fixed Huffman RFC 1950 zlib compressor,
 * round-trip self-verifies via base/base_i18n.h (base/base_inflate.h), and emits:
 *   - gen/i18n_ids.h  (I18N_KEY_* enum + counts)
 *   - gen/i18n_blob.h (kNoteI18nZlib[] + NOTE_I18N_ZLIB_LEN + NOTE_I18N_RAW_LEN)
 *
 * Usage: build/tools/gen_i18n [translations.csv] [gen/i18n_ids.h] [gen/i18n_blob.h]
 */

#include "base/nob.h"
#include "base/base_i18n.h"

enum {
    GI18N_MAX_LOCALES = 32,    GI18N_MAX_KEYS      = 4096,  GI18N_MAX_COLS    = GI18N_MAX_LOCALES + 2,
    GI18N_OUT_CAP     = 4 * 1024 * 1024,                    GI18N_ARENA_MB    = 8,
    GI18N_POOL_INIT_CAP = 65536, GI18N_LZ_HASH_BITS = 15,   GI18N_LZ_HASH_SIZE = 1 << GI18N_LZ_HASH_BITS,
    GI18N_LZ_HASH_MASK = GI18N_LZ_HASH_SIZE - 1,            GI18N_LZ_WIN_SIZE = 32768,
    GI18N_LZ_MIN_MATCH = 3,    GI18N_LZ_MAX_MATCH  = 258,   GI18N_LZ_MAX_CHAIN = 96,
    GI18N_LZ_LAZY_LIM  = 128,  GI18N_HUFF_NODES    = 600,   GI18N_CLEN_MAX_BITS = 7,
    GI18N_LIT_MAX_BITS = 15,
};

typedef struct {
    Str key;
    Str ctx;
    Str vals[GI18N_MAX_LOCALES];
    i32 line_no;
} CsvRow;

typedef struct {
    i32    locale_count;
    Str    loc_code[GI18N_MAX_LOCALES];
    Str    loc_name_en[GI18N_MAX_LOCALES];
    Str    loc_name_native[GI18N_MAX_LOCALES];
    i32    loc_translated[GI18N_MAX_LOCALES];
    CsvRow *rows;
    i32    row_count;
} CsvDoc;

/* ---- Strict RFC 3629 UTF-8 & Placeholder Validators ---- */

static b32 gi18n_valid_utf8(Str s) {
    for (isize i = 0; i < s.len;) {
        u8 c = s.data[i];
        if (c == 0u) return 0;
        if (c < 0x80u) {
            i++;
            continue;
        }
        isize need = ((c & 0xE0u) == 0xC0u) ? 2 : (((c & 0xF0u) == 0xE0u) ? 3 : (((c & 0xF8u) == 0xF0u) ? 4 : 0));
        if (need == 0 || i + need > s.len) return 0;
        u32 cp = (u32)(c & (u8)(0x7Fu >> need));
        for (isize k = 1; k < need; ++k) {
            u8 b = s.data[i + k];
            if ((b & 0xC0u) != 0x80u) return 0;
            cp = (cp << 6u) | (u32)(b & 0x3Fu);
        }
        static const u32 kMinCp[5] = { 0u, 0u, 0x80u, 0x800u, 0x10000u };
        if (cp < kMinCp[need] || cp > 0x10FFFFu || (cp >= 0xD800u && cp <= 0xDFFFu)) return 0;
        i += need;
    }
    return 1;
}

static b32 gi18n_valid_key(Str k) {
    if (k.len <= 0) return 0;
    for (isize i = 0; i < k.len; ++i) {
        if (!ascii_is_alnum(k.data[i]) && k.data[i] != '_') return 0;
    }
    return 1;
}

static u32 gi18n_placeholder_mask(Str s) {
    u32 mask = 0u;
    for (isize i = 0; i + 2 < s.len; ++i) {
        if (s.data[i] == '{' && ascii_is_digit(s.data[i + 1]) && s.data[i + 2] == '}') {
            mask |= 1u << (u32)(s.data[i + 1] - '0');
            i += 2;
        }
    }
    return mask;
}

/* ---- RFC 4180 CSV Parser ---- */

static b32 gi18n_csv_next_row(Arena *a, const u8 *src, isize len, isize *io_pos,
                              i32 *io_line, Str *cols, i32 max_cols, i32 *out_ncols) {
    isize p = *io_pos;
    *out_ncols = 0;
    if (p >= len) return 0;
    i32 nc = 0;
    for (;;) {
        if (nc >= max_cols) return 0;
        if (p < len && src[p] == '"') {
            p++;
            isize start = p;
            isize scan = p;
            b32 has_esc = 0;
            while (scan < len) {
                if (src[scan] == '"') {
                    if (scan + 1 < len && src[scan + 1] == '"') {
                        has_esc = 1;
                        scan += 2;
                        continue;
                    }
                    break;
                }
                if (src[scan] == '\n') (*io_line)++;
                scan++;
            }
            if (scan >= len || src[scan] != '"') return 0;
            if (!has_esc) {
                cols[nc++] = str_make(src + start, scan - start);
            } else {
                u8 *tmp = arena_push_raw(a, u8, (scan - start) + 1);
                isize ol = 0;
                for (; p < scan; p++) {
                    tmp[ol++] = src[p];
                    if (src[p] == '"' && p + 1 < scan && src[p + 1] == '"') p++;
                }
                tmp[ol] = 0u;
                cols[nc++] = str_make(tmp, ol);
            }
            p = scan + 1;
        } else {
            isize start = p;
            while (p < len && src[p] != ',' && src[p] != '\n' && src[p] != '\r') p++;
            cols[nc++] = str_make(src + start, p - start);
        }
        if (p < len && src[p] == ',') {
            p++;
            continue;
        }
        if (p < len && src[p] == '\r') p++;
        if (p < len && src[p] == '\n') {
            p++;
            (*io_line)++;
        }
        break;
    }
    *io_pos = p;
    *out_ncols = nc;
    return 1;
}

static b32 gi18n_parse_meta_row(const char *path, i32 line_no, const char *tag,
                                const Str *cols, i32 nc, i32 loc_cnt, Str *dst) {
    for (i32 li = 0; li < loc_cnt && li + 2 < nc; ++li) {
        Str v = str_trim(cols[li + 2]);
        if (!gi18n_valid_utf8(v)) {
            nob_err("gen_i18n: %s:%d: invalid UTF-8 in %s\n", path, line_no, tag);
            return 0;
        }
        if (v.len > 0) dst[li] = v;
    }
    return 1;
}

static b32 gi18n_parse_csv(Arena *a, const char *path, const u8 *raw, isize raw_len, CsvDoc *doc) {
    mem_zero(doc, sizeof(*doc));
    doc->rows = arena_push(a, CsvRow, GI18N_MAX_KEYS);
    isize pos = (raw_len >= 3 && raw[0] == 0xEFu && raw[1] == 0xBBu && raw[2] == 0xBFu) ? 3 : 0;
    i32 line_no = 1;
    b32 got_hdr = 0;
    Str cols[GI18N_MAX_COLS];

    while (pos < raw_len) {
        i32 row_line = line_no;
        i32 nc = 0;
        if (!gi18n_csv_next_row(a, raw, raw_len, &pos, &line_no, cols, GI18N_MAX_COLS, &nc)) {
            nob_err("gen_i18n: %s:%d: malformed CSV row\n", path, row_line);
            return 0;
        }
        if ((nc == 1 && str_trim(cols[0]).len == 0) || (cols[0].len > 0 && cols[0].data[0] == '#')) continue;
        if (!got_hdr) {
            if (nc < 3 || !str_eq(str_trim(cols[0]), STR("key")) || !str_eq(str_trim(cols[1]), STR("context"))) {
                nob_err("gen_i18n: %s:%d: header must start with key,context,en,...\n", path, row_line);
                return 0;
            }
            doc->locale_count = nc - 2;
            if (doc->locale_count > GI18N_MAX_LOCALES) {
                nob_err("gen_i18n: %s:%d: too many locales (%d)\n", path, row_line, doc->locale_count);
                return 0;
            }
            for (i32 li = 0; li < doc->locale_count; ++li) {
                doc->loc_code[li] = doc->loc_name_en[li] = doc->loc_name_native[li] = str_trim(cols[li + 2]);
                if (doc->loc_code[li].len <= 0 || !gi18n_valid_utf8(doc->loc_code[li])) {
                    nob_err("gen_i18n: %s:%d: invalid locale code at col %d\n", path, row_line, li + 3);
                    return 0;
                }
            }
            got_hdr = 1;
            continue;
        }

        Str k = str_trim(cols[0]);
        if (str_eq(k, STR("@lang_en"))) {
            if (!gi18n_parse_meta_row(path, row_line, "@lang_en", cols, nc, doc->locale_count, doc->loc_name_en)) return 0;
            continue;
        }
        if (str_eq(k, STR("@lang_native"))) {
            if (!gi18n_parse_meta_row(path, row_line, "@lang_native", cols, nc, doc->locale_count, doc->loc_name_native)) return 0;
            continue;
        }
        if (!gi18n_valid_key(k) || doc->row_count >= GI18N_MAX_KEYS) {
            nob_err("gen_i18n: %s:%d: invalid or overflow key '%.*s'\n", path, row_line, (int)k.len, k.cdata);
            return 0;
        }
        for (i32 prev = 0; prev < doc->row_count; ++prev) {
            if (str_eq_nocase(doc->rows[prev].key, k)) {
                nob_err("gen_i18n: %s:%d: duplicate key '%.*s' (first at line %d)\n",
                        path, row_line, (int)k.len, k.cdata, doc->rows[prev].line_no);
                return 0;
            }
        }

        CsvRow *r = &doc->rows[doc->row_count++];
        mem_zero(r, sizeof(*r));
        r->key = k;
        r->ctx = str_trim(cols[1]);
        r->line_no = row_line;
        if (!gi18n_valid_utf8(r->ctx)) {
            nob_err("gen_i18n: %s:%d: invalid UTF-8 in context\n", path, row_line);
            return 0;
        }
        for (i32 li = 0; li < doc->locale_count; ++li) {
            Str v = (li + 2 < nc) ? cols[li + 2] : STR_EMPTY;
            if (!gi18n_valid_utf8(v)) {
                nob_err("gen_i18n: %s:%d: invalid UTF-8 in key '%.*s' locale '%.*s'\n",
                        path, row_line, (int)k.len, k.cdata, (int)doc->loc_code[li].len, doc->loc_code[li].cdata);
                return 0;
            }
            r->vals[li] = v;
        }
        if (r->vals[0].len <= 0) {
            nob_err("gen_i18n: %s:%d: empty English string for key '%.*s'\n", path, row_line, (int)k.len, k.cdata);
            return 0;
        }
        doc->loc_translated[0]++;
        u32 en_mask = gi18n_placeholder_mask(r->vals[0]);
        for (i32 li = 1; li < doc->locale_count; ++li) {
            if (r->vals[li].len <= 0) continue;
            doc->loc_translated[li]++;
            u32 tr_mask = gi18n_placeholder_mask(r->vals[li]);
            if (tr_mask != en_mask) {
                nob_err("gen_i18n: %s:%d: placeholder mismatch for '%.*s' [%.*s] (en=0x%X got=0x%X)\n",
                        path, row_line, (int)k.len, k.cdata,
                        (int)doc->loc_code[li].len, doc->loc_code[li].cdata, en_mask, tr_mask);
                return 0;
            }
        }
    }
    if (!got_hdr || doc->row_count <= 0) {
        nob_err("gen_i18n: %s: no translation rows found\n", path);
        return 0;
    }
    return 1;
}

/* ---- NDI2 Binary Blob Builder ---- */

typedef struct {
    u8   *data;
    isize len;
    isize cap;
    u32  *ht_off;
    u32   ht_cap;
    u32   ht_used;
} StrPool;

static void pool_init(StrPool *p) {
    mem_zero(p, sizeof(*p));
    p->cap = GI18N_POOL_INIT_CAP;
    p->data = (u8 *)os_mem_alloc((usize)p->cap);
    p->data[0] = 0u;
    p->len = 1;
    p->ht_cap = 4096u;
    p->ht_off = (u32 *)os_mem_calloc(p->ht_cap, sizeof(u32));
}

static void pool_free(StrPool *p) {
    os_mem_free(p->data);
    os_mem_free(p->ht_off);
    mem_zero(p, sizeof(*p));
}

static u32 pool_intern(StrPool *p, Str s) {
    if (s.len <= 0) return 0u;
    if ((p->ht_used + 1u) * 2u >= p->ht_cap) {
        u32 ncap = p->ht_cap * 2u;
        u32 *nht = (u32 *)os_mem_calloc(ncap, sizeof(u32));
        u32 nmask = ncap - 1u;
        for (u32 i = 0u; i < p->ht_cap; ++i) {
            u32 off = p->ht_off[i];
            if (off == 0u) continue;
            u32 sl = (u32)(hash64_str(str_from_cstr((const char *)(p->data + off))) & (u64)nmask);
            while (nht[sl] != 0u) sl = (sl + 1u) & nmask;
            nht[sl] = off;
        }
        os_mem_free(p->ht_off);
        p->ht_off = nht;
        p->ht_cap = ncap;
    }
    u32 mask = p->ht_cap - 1u;
    u32 slot = (u32)(hash64_str(s) & (u64)mask);
    while (p->ht_off[slot] != 0u) {
        u32 off = p->ht_off[slot];
        if (str_eq(s, str_from_cstr((const char *)(p->data + off)))) return off;
        slot = (slot + 1u) & mask;
    }
    while (p->len + s.len + 1 > p->cap) {
        p->cap *= 2;
        p->data = (u8 *)os_mem_realloc(p->data, (usize)p->cap);
    }
    u32 off = (u32)p->len;
    mem_copy(p->data + p->len, s.data, (usize)s.len);
    p->len += s.len;
    p->data[p->len++] = 0u;
    p->ht_off[slot] = off;
    p->ht_used++;
    return off;
}

static void wr_u32(u8 *dst, u32 v) {
    dst[0] = (u8)(v & 0xFFu);
    dst[1] = (u8)((v >> 8u) & 0xFFu);
    dst[2] = (u8)((v >> 16u) & 0xFFu);
    dst[3] = (u8)((v >> 24u) & 0xFFu);
}

static void wr_u64(u8 *dst, u64 v) {
    wr_u32(dst, (u32)(v & 0xFFFFFFFFull));
    wr_u32(dst + 4, (u32)(v >> 32u));
}

typedef struct { u64 hash; u32 key_id; u32 ctx_off; } HashSlot;

static void hash_table_insert(HashSlot *slots, u32 cap, const StrPool *pool, const CsvDoc *doc,
                              Str ctx, Str en, u32 ctx_off, u32 key_id) {
    u64 h = base_i18n_hash_key(ctx, en);
    u32 mask = cap - 1u;
    u32 idx = (u32)(h & (u64)mask);
    for (u32 step = 0u; step < cap; ++step) {
        if (slots[idx].key_id == BASE_I18N_HASH_EMPTY) {
            slots[idx] = (HashSlot){ h, key_id, ctx_off };
            return;
        }
        if (slots[idx].hash == h) {
            Str sc = str_from_cstr((const char *)(pool->data + slots[idx].ctx_off));
            if (str_eq(sc, ctx) && str_eq(doc->rows[slots[idx].key_id].vals[0], en)) return;
        }
        idx = (idx + 1u) & mask;
    }
}

static u8 *gi18n_build_ndi2(const CsvDoc *doc, isize *out_len) {
    StrPool pool;
    pool_init(&pool);

    u32 loc_code_off[GI18N_MAX_LOCALES];
    u32 loc_en_off[GI18N_MAX_LOCALES];
    u32 loc_nat_off[GI18N_MAX_LOCALES];
    for (i32 li = 0; li < doc->locale_count; ++li) {
        loc_code_off[li] = pool_intern(&pool, doc->loc_code[li]);
        loc_en_off[li] = pool_intern(&pool, doc->loc_name_en[li]);
        loc_nat_off[li] = pool_intern(&pool, doc->loc_name_native[li]);
    }

    u32 *tables = (u32 *)os_mem_calloc((usize)doc->locale_count * (usize)doc->row_count, sizeof(u32));
    u32 *ctx_offs = (u32 *)os_mem_calloc((usize)doc->row_count, sizeof(u32));
    for (i32 ki = 0; ki < doc->row_count; ++ki) {
        ctx_offs[ki] = pool_intern(&pool, doc->rows[ki].ctx);
        u32 en_off = pool_intern(&pool, doc->rows[ki].vals[0]);
        tables[ki] = en_off;
        for (i32 li = 1; li < doc->locale_count; ++li) {
            Str v = doc->rows[ki].vals[li];
            tables[(usize)li * (usize)doc->row_count + (usize)ki] = (v.len > 0) ? pool_intern(&pool, v) : en_off;
        }
    }

    u32 hcap = 16u;
    while (hcap < (u32)doc->row_count * 4u + 1u) hcap <<= 1u;
    HashSlot *hslots = (HashSlot *)os_mem_alloc((usize)hcap * sizeof(HashSlot));
    for (u32 i = 0u; i < hcap; ++i) hslots[i] = (HashSlot){ 0ull, BASE_I18N_HASH_EMPTY, 0u };

    for (i32 pass = 0; pass < 3; ++pass) {
        for (i32 ki = 0; ki < doc->row_count; ++ki) {
            b32 has_ctx = (doc->rows[ki].ctx.len > 0) ? 1 : 0;
            if (pass == 0 && !has_ctx) {
                hash_table_insert(hslots, hcap, &pool, doc, STR_EMPTY, doc->rows[ki].vals[0], 0u, (u32)ki);
            } else if (pass == 1 && has_ctx) {
                hash_table_insert(hslots, hcap, &pool, doc, doc->rows[ki].ctx, doc->rows[ki].vals[0], ctx_offs[ki], (u32)ki);
            } else if (pass == 2 && has_ctx) {
                hash_table_insert(hslots, hcap, &pool, doc, STR_EMPTY, doc->rows[ki].vals[0], 0u, (u32)ki);
            }
        }
    }

    u32 en_hash_off = BASE_I18N_HDR_SIZE;
    u32 locale_desc_off = en_hash_off + hcap * (u32)BASE_I18N_HSLOT_SIZE;
    u32 tables_off = locale_desc_off + (u32)doc->locale_count * (u32)BASE_I18N_DESC_SIZE;
    u32 strings_off = tables_off + (u32)doc->locale_count * (u32)doc->row_count * (u32)BASE_I18N_U32_BYTES;
    isize total_len = (isize)strings_off + pool.len;

    u8 *blob = (u8 *)os_mem_calloc(1u, (usize)total_len);
    wr_u32(blob + 0, BASE_I18N_MAGIC);
    wr_u32(blob + BASE_I18N_HDR_OFF_VER, BASE_I18N_VERSION);
    wr_u32(blob + BASE_I18N_HDR_OFF_KEYS, (u32)doc->row_count);
    wr_u32(blob + BASE_I18N_HDR_OFF_LOCALES, (u32)doc->locale_count);
    wr_u32(blob + BASE_I18N_HDR_OFF_HCAP, hcap);
    wr_u32(blob + BASE_I18N_HDR_OFF_HOFF, en_hash_off);
    wr_u32(blob + BASE_I18N_HDR_OFF_LOFF, locale_desc_off);
    wr_u32(blob + BASE_I18N_HDR_OFF_SOFF, strings_off);

    for (u32 i = 0u; i < hcap; ++i) {
        u8 *dst = blob + en_hash_off + (usize)i * (usize)BASE_I18N_HSLOT_SIZE;
        wr_u64(dst, hslots[i].hash);
        wr_u32(dst + BASE_I18N_HSLOT_OFF_KEY, hslots[i].key_id);
        wr_u32(dst + BASE_I18N_HSLOT_OFF_CTX, hslots[i].ctx_off);
    }
    for (i32 li = 0; li < doc->locale_count; ++li) {
        u32 tbl_off = tables_off + (u32)li * (u32)doc->row_count * (u32)BASE_I18N_U32_BYTES;
        u8 *d = blob + locale_desc_off + (usize)li * (usize)BASE_I18N_DESC_SIZE;
        wr_u32(d, loc_code_off[li]);
        wr_u32(d + BASE_I18N_DESC_OFF_EN, loc_en_off[li]);
        wr_u32(d + BASE_I18N_DESC_OFF_NAT, loc_nat_off[li]);
        wr_u32(d + BASE_I18N_DESC_OFF_TBL, tbl_off);
        for (i32 ki = 0; ki < doc->row_count; ++ki) {
            wr_u32(blob + tbl_off + (usize)ki * (usize)BASE_I18N_U32_BYTES,
                   tables[(usize)li * (usize)doc->row_count + (usize)ki]);
        }
    }
    mem_copy(blob + strings_off, pool.data, (usize)pool.len);

    os_mem_free(hslots);
    os_mem_free(tables);
    os_mem_free(ctx_offs);
    pool_free(&pool);
    *out_len = total_len;
    return blob;
}

/* ---- Self-Contained RFC 1950 / RFC 1951 Zlib Compressor (LZ77 + Dynamic/Fixed Huffman) ---- */

typedef struct { u16 lit_len; u16 dist; } LzTok;
typedef struct { u8 *buf; isize cap; isize len; u64 bits; i32 cnt; } BitW;

static void bw_put(BitW *w, u32 val, i32 nbits) {
    w->bits |= ((u64)val & ((1ull << (u32)nbits) - 1ull)) << (u32)w->cnt;
    w->cnt += nbits;
    while (w->cnt >= 8) {
        if (w->len < w->cap) w->buf[w->len++] = (u8)(w->bits & 0xFFu);
        w->bits >>= 8u;
        w->cnt -= 8;
    }
}

static void bw_flush(BitW *w) {
    if (w->cnt > 0 && w->len < w->cap) w->buf[w->len++] = (u8)(w->bits & 0xFFu);
    w->bits = 0ull;
    w->cnt = 0;
}

static u32 bit_rev(u32 v, i32 nbits) {
    u32 r = 0u;
    for (i32 i = 0; i < nbits; ++i) {
        r = (r << 1u) | (v & 1u);
        v >>= 1u;
    }
    return r;
}

static u32 lz_hash3(const u8 *p) {
    return (((u32)p[0] << 10u) ^ ((u32)p[1] << 5u) ^ (u32)p[2]) & (u32)GI18N_LZ_HASH_MASK;
}

static void lz_find_match(const u8 *src, isize len, isize pos, const i32 *head, const i32 *prev,
                          i32 *out_len, i32 *out_dist) {
    *out_len = 0;
    *out_dist = 0;
    if (pos + GI18N_LZ_MIN_MATCH > len) return;
    isize max_ml = isize_min(GI18N_LZ_MAX_MATCH, len - pos);
    i32 cur = head[lz_hash3(src + pos)];
    i32 best_l = GI18N_LZ_MIN_MATCH - 1;
    i32 best_d = 0;
    for (i32 probes = 0; cur >= 0 && probes < GI18N_LZ_MAX_CHAIN; ++probes) {
        isize d = pos - (isize)cur;
        if (d <= 0 || d > GI18N_LZ_WIN_SIZE) break;
        if (src[cur + best_l] == src[pos + best_l] && src[cur] == src[pos] && src[cur + 1] == src[pos + 1]) {
            i32 ml = 2;
            while (ml < max_ml && src[cur + ml] == src[pos + ml]) ml++;
            if (ml > best_l) {
                best_l = ml;
                best_d = (i32)d;
                if (best_l >= max_ml) break;
            }
        }
        cur = prev[cur];
    }
    if (best_l >= GI18N_LZ_MIN_MATCH) {
        *out_len = best_l;
        *out_dist = best_d;
    }
}

static isize lz77_tokenize(const u8 *src, isize len, LzTok *toks) {
    i32 *head = (i32 *)os_mem_alloc((usize)GI18N_LZ_HASH_SIZE * sizeof(i32));
    i32 *prev = (i32 *)os_mem_alloc((usize)isize_max(1, len) * sizeof(i32));
    for (i32 i = 0; i < GI18N_LZ_HASH_SIZE; ++i) head[i] = -1;
    isize nt = 0;
    for (isize pos = 0; pos < len;) {
        i32 ml = 0;
        i32 md = 0;
        lz_find_match(src, len, pos, head, prev, &ml, &md);
        if (pos + GI18N_LZ_MIN_MATCH <= len) {
            u32 h = lz_hash3(src + pos);
            prev[pos] = head[h];
            head[h] = (i32)pos;
        }
        if (ml >= GI18N_LZ_MIN_MATCH && ml < GI18N_LZ_LAZY_LIM && pos + 1 + GI18N_LZ_MIN_MATCH <= len) {
            i32 nl = 0;
            i32 nd = 0;
            lz_find_match(src, len, pos + 1, head, prev, &nl, &nd);
            if (nl > ml + 1) {
                toks[nt++] = (LzTok){ (u16)src[pos++], 0u };
                continue;
            }
        }
        if (ml >= GI18N_LZ_MIN_MATCH) {
            toks[nt++] = (LzTok){ (u16)ml, (u16)md };
            for (i32 k = 1; k < ml && pos + k + GI18N_LZ_MIN_MATCH <= len; ++k) {
                u32 h = lz_hash3(src + pos + k);
                prev[pos + k] = head[h];
                head[h] = (i32)(pos + k);
            }
            pos += ml;
        } else {
            toks[nt++] = (LzTok){ (u16)src[pos++], 0u };
        }
    }
    os_mem_free(head);
    os_mem_free(prev);
    return nt;
}

static i32 deflate_tbl_code(i32 val, const u16 *bases, const u8 *extras, i32 count,
                            i32 sym_base, u32 *out_extra, i32 *out_ebits) {
    for (i32 i = count - 1; i >= 0; --i) {
        if (val >= (i32)bases[i]) {
            *out_extra = (u32)(val - (i32)bases[i]);
            *out_ebits = (i32)extras[i];
            return sym_base + i;
        }
    }
    *out_extra = 0u;
    *out_ebits = 0;
    return sym_base;
}

static void huff_build_lens(const u32 *freq, i32 n, i32 max_bits, u8 *out_lens) {
    mem_zero(out_lens, (usize)n);
    u64 w[GI18N_HUFF_NODES];
    i32 parent[GI18N_HUFF_NODES];
    b32 alive[GI18N_HUFF_NODES];
    i32 active = 0;
    i32 last_sym = 0;
    for (i32 i = 0; i < n; ++i) {
        w[i] = freq[i];
        parent[i] = -1;
        alive[i] = (freq[i] > 0u) ? 1 : 0;
        if (alive[i]) {
            active++;
            last_sym = i;
        }
    }
    if (active == 0) return;
    if (active == 1) {
        out_lens[last_sym] = 1u;
        return;
    }
    i32 nodes = n;
    for (i32 step = 1; step < active; ++step) {
        i32 a = -1;
        i32 b = -1;
        for (i32 i = 0; i < nodes; ++i) {
            if (!alive[i]) continue;
            if (a < 0 || w[i] < w[a]) {
                b = a;
                a = i;
            } else if (b < 0 || w[i] < w[b]) {
                b = i;
            }
        }
        alive[a] = alive[b] = 0;
        parent[a] = parent[b] = nodes;
        w[nodes] = w[a] + w[b];
        parent[nodes] = -1;
        alive[nodes++] = 1;
    }
    b32 over = 0;
    for (i32 i = 0; i < n; ++i) {
        if (freq[i] == 0u) continue;
        i32 d = 0;
        for (i32 cur = i; parent[cur] >= 0; cur = parent[cur]) d++;
        if (d > max_bits) {
            d = max_bits;
            over = 1;
        }
        out_lens[i] = (u8)d;
    }
    if (!over) return;
    u32 target = 1u << (u32)max_bits;
    u32 kraft = 0u;
    for (i32 i = 0; i < n; ++i) {
        if (out_lens[i] > 0u) kraft += 1u << (u32)(max_bits - (i32)out_lens[i]);
    }
    while (kraft > target) {
        i32 pick = -1;
        for (i32 i = 0; i < n; ++i) {
            if (out_lens[i] == 0u || out_lens[i] >= (u8)max_bits) continue;
            if (pick < 0 || out_lens[i] > out_lens[pick] || (out_lens[i] == out_lens[pick] && freq[i] < freq[pick])) pick = i;
        }
        if (pick < 0) break;
        out_lens[pick]++;
        kraft -= 1u << (u32)(max_bits - (i32)out_lens[pick]);
    }
    while (kraft < target) {
        i32 pick = -1;
        for (i32 i = 0; i < n; ++i) {
            if (out_lens[i] <= 1u) continue;
            u32 gain = 1u << (u32)(max_bits - (i32)out_lens[i]);
            if (kraft + gain > target) continue;
            if (pick < 0 || out_lens[i] < out_lens[pick] || (out_lens[i] == out_lens[pick] && freq[i] > freq[pick])) pick = i;
        }
        if (pick < 0) break;
        kraft += 1u << (u32)(max_bits - (i32)out_lens[pick]);
        out_lens[pick]--;
    }
}

static void huff_build_codes(const u8 *lens, i32 n, u16 *out_rev_codes) {
    u16 bl_count[INF_MAX_BITS + 1];
    u16 next_code[INF_MAX_BITS + 1];
    mem_zero(bl_count, sizeof(bl_count));
    mem_zero(next_code, sizeof(next_code));
    for (i32 i = 0; i < n; ++i) {
        if (lens[i] > 0u) bl_count[lens[i]]++;
    }
    u32 code = 0u;
    for (i32 b = 1; b <= INF_MAX_BITS; ++b) {
        code = (code + bl_count[b - 1]) << 1u;
        next_code[b] = (u16)code;
    }
    for (i32 i = 0; i < n; ++i) {
        i32 l = (i32)lens[i];
        out_rev_codes[i] = (l > 0) ? (u16)bit_rev(next_code[l]++, l) : 0u;
    }
}

static void deflate_emit_tokens(BitW *w, const LzTok *toks, isize nt,
                                const u16 *lc, const u8 *ll, const u16 *dc, const u8 *dl) {
    const InfDeflateTables *t = inf_deflate_tables();
    for (isize i = 0; i < nt; ++i) {
        if (toks[i].dist == 0u) {
            u32 sym = toks[i].lit_len;
            bw_put(w, lc[sym], (i32)ll[sym]);
            continue;
        }
        u32 ex = 0u;
        i32 eb = 0;
        i32 lsym = deflate_tbl_code((i32)toks[i].lit_len, t->len_base, t->len_extra, INF_LEN_TABLE_COUNT, INF_LEN_SYM_BASE, &ex, &eb);
        bw_put(w, lc[lsym], (i32)ll[lsym]);
        if (eb > 0) bw_put(w, ex, eb);
        i32 dsym = deflate_tbl_code((i32)toks[i].dist, t->dist_base, t->dist_extra, INF_DIST_VALID_MAX, 0, &ex, &eb);
        bw_put(w, dc[dsym], (i32)dl[dsym]);
        if (eb > 0) bw_put(w, ex, eb);
    }
    bw_put(w, lc[INF_EOB_SYM], (i32)ll[INF_EOB_SYM]);
}

static isize deflate_encode_fixed(const LzTok *toks, isize nt, u8 *out, isize cap) {
    u8 ll[INF_LITLEN_MAX];
    u8 dl[INF_DIST_MAX];
    u16 lc[INF_LITLEN_MAX];
    u16 dc[INF_DIST_MAX];
    for (i32 i = 0; i < INF_LITLEN_MAX; ++i) {
        ll[i] = (i < INF_FIXED_LIT0_END) ? INF_FIXED_LEN_8
              : ((i < INF_FIXED_LIT1_END) ? INF_FIXED_LEN_9
              : ((i < INF_FIXED_LIT2_END) ? INF_FIXED_LEN_7 : INF_FIXED_LEN_8));
    }
    mem_set(dl, INF_FIXED_DIST_LEN, sizeof(dl));
    huff_build_codes(ll, INF_LITLEN_MAX, lc);
    huff_build_codes(dl, INF_DIST_MAX, dc);
    BitW w = { out, cap, 0, 0ull, 0 };
    bw_put(&w, 1u, 1);
    bw_put(&w, INF_BTYPE_FIXED, 2);
    deflate_emit_tokens(&w, toks, nt, lc, ll, dc, dl);
    bw_flush(&w);
    return w.len;
}

static isize deflate_encode_dynamic(const LzTok *toks, isize nt, u8 *out, isize cap) {
    static const u8 kClenOrd[INF_CLEN_MAX] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15,
    };
    const InfDeflateTables *t = inf_deflate_tables();
    u32 lfreq[INF_LITLEN_VALID_MAX];
    u32 dfreq[INF_DIST_VALID_MAX];
    mem_zero(lfreq, sizeof(lfreq));
    mem_zero(dfreq, sizeof(dfreq));
    lfreq[INF_EOB_SYM] = 1u;
    b32 any_dist = 0;
    for (isize i = 0; i < nt; ++i) {
        if (toks[i].dist == 0u) {
            lfreq[toks[i].lit_len]++;
        } else {
            u32 ex = 0u;
            i32 eb = 0;
            lfreq[deflate_tbl_code((i32)toks[i].lit_len, t->len_base, t->len_extra, INF_LEN_TABLE_COUNT, INF_LEN_SYM_BASE, &ex, &eb)]++;
            dfreq[deflate_tbl_code((i32)toks[i].dist, t->dist_base, t->dist_extra, INF_DIST_VALID_MAX, 0, &ex, &eb)]++;
            any_dist = 1;
        }
    }
    if (!any_dist) dfreq[0] = 1u;

    u8 ll[INF_LITLEN_VALID_MAX];
    u8 dl[INF_DIST_VALID_MAX];
    u16 lc[INF_LITLEN_VALID_MAX];
    u16 dc[INF_DIST_VALID_MAX];
    huff_build_lens(lfreq, INF_LITLEN_VALID_MAX, GI18N_LIT_MAX_BITS, ll);
    huff_build_lens(dfreq, INF_DIST_VALID_MAX, GI18N_LIT_MAX_BITS, dl);
    huff_build_codes(ll, INF_LITLEN_VALID_MAX, lc);
    huff_build_codes(dl, INF_DIST_VALID_MAX, dc);

    i32 hlit = INF_LITLEN_VALID_MAX;
    while (hlit > INF_HLIT_BASE && ll[hlit - 1] == 0u) hlit--;
    i32 hdist = INF_DIST_VALID_MAX;
    while (hdist > INF_HDIST_BASE && dl[hdist - 1] == 0u) hdist--;

    u8 comb[INF_ALL_LENS_MAX];
    mem_copy(comb, ll, (usize)hlit);
    mem_copy(comb + hlit, dl, (usize)hdist);
    i32 total = hlit + hdist;

    u8 rle_sym[INF_ALL_LENS_MAX];
    u8 rle_ext[INF_ALL_LENS_MAX];
    i32 rle_n = 0;
    u32 cfreq[INF_CLEN_MAX];
    mem_zero(cfreq, sizeof(cfreq));
    for (i32 i = 0; i < total;) {
        u8 v = comb[i];
        i32 run = 1;
        while (i + run < total && comb[i + run] == v) run++;
        i += run;
        if (v == 0u) {
            while (run >= 11) {
                i32 tk = i32_min(run, 138);
                rle_sym[rle_n] = 18u;
                rle_ext[rle_n++] = (u8)(tk - 11);
                cfreq[18]++;
                run -= tk;
            }
            if (run >= 3) {
                rle_sym[rle_n] = 17u;
                rle_ext[rle_n++] = (u8)(run - 3);
                cfreq[17]++;
                run = 0;
            }
        } else {
            rle_sym[rle_n] = v;
            rle_ext[rle_n++] = 0u;
            cfreq[v]++;
            run--;
            while (run >= 3) {
                i32 tk = i32_min(run, 6);
                rle_sym[rle_n] = 16u;
                rle_ext[rle_n++] = (u8)(tk - 3);
                cfreq[16]++;
                run -= tk;
            }
        }
        while (run-- > 0) {
            rle_sym[rle_n] = v;
            rle_ext[rle_n++] = 0u;
            cfreq[v]++;
        }
    }

    u8 cl[INF_CLEN_MAX];
    u16 cc[INF_CLEN_MAX];
    huff_build_lens(cfreq, INF_CLEN_MAX, GI18N_CLEN_MAX_BITS, cl);
    huff_build_codes(cl, INF_CLEN_MAX, cc);
    i32 hclen = INF_CLEN_MAX;
    while (hclen > INF_HCLEN_BASE && cl[kClenOrd[hclen - 1]] == 0u) hclen--;

    BitW w = { out, cap, 0, 0ull, 0 };
    bw_put(&w, 1u, 1);
    bw_put(&w, INF_BTYPE_DYNAMIC, 2);
    bw_put(&w, (u32)(hlit - INF_HLIT_BASE), INF_HLIT_BITS);
    bw_put(&w, (u32)(hdist - INF_HDIST_BASE), INF_HDIST_BITS);
    bw_put(&w, (u32)(hclen - INF_HCLEN_BASE), INF_HCLEN_BITS);
    for (i32 i = 0; i < hclen; ++i) bw_put(&w, cl[kClenOrd[i]], INF_CLEN_ELEM_BITS);
    for (i32 i = 0; i < rle_n; ++i) {
        u8 s = rle_sym[i];
        bw_put(&w, cc[s], (i32)cl[s]);
        if (s == 16u) bw_put(&w, rle_ext[i], 2);
        else if (s == 17u) bw_put(&w, rle_ext[i], 3);
        else if (s == 18u) bw_put(&w, rle_ext[i], 7);
    }
    deflate_emit_tokens(&w, toks, nt, lc, ll, dc, dl);
    bw_flush(&w);
    return w.len;
}

static u8 *gi18n_zlib_compress(const u8 *raw, isize raw_len, isize *out_zlen) {
    isize dcap = raw_len + raw_len / 4 + 4096;
    LzTok *toks = (LzTok *)os_mem_alloc((usize)isize_max(1, raw_len) * sizeof(LzTok));
    isize nt = lz77_tokenize(raw, raw_len, toks);
    u8 *dyn_buf = (u8 *)os_mem_alloc((usize)dcap);
    u8 *fix_buf = (u8 *)os_mem_alloc((usize)dcap);
    isize dyn_len = deflate_encode_dynamic(toks, nt, dyn_buf, dcap);
    isize fix_len = deflate_encode_fixed(toks, nt, fix_buf, dcap);
    os_mem_free(toks);

    const u8 *best = (dyn_len <= fix_len) ? dyn_buf : fix_buf;
    isize best_len = (dyn_len <= fix_len) ? dyn_len : fix_len;
    isize zlen = INF_ZLIB_HDR_BYTES + best_len + INF_ZLIB_TRAIL_BYTES;
    u8 *zbuf = (u8 *)os_mem_alloc((usize)zlen);
    zbuf[0] = 0x78u;
    zbuf[1] = 0x9Cu;
    mem_copy(zbuf + INF_ZLIB_HDR_BYTES, best, (usize)best_len);
    u32 adler = inf_adler32(raw, raw_len);
    u8 *tr = zbuf + INF_ZLIB_HDR_BYTES + best_len;
    tr[0] = (u8)((adler >> 24u) & 0xFFu);
    tr[1] = (u8)((adler >> 16u) & 0xFFu);
    tr[2] = (u8)((adler >> 8u) & 0xFFu);
    tr[3] = (u8)(adler & 0xFFu);
    os_mem_free(dyn_buf);
    os_mem_free(fix_buf);
    *out_zlen = zlen;
    return zbuf;
}

/* ---- Round-Trip Self-Verification & Header Emitters ---- */

static b32 gi18n_self_verify(const CsvDoc *doc, const u8 *raw, isize raw_len, const u8 *zbuf, isize zlen) {
    Arena va = arena_create(isize_max(KB(256), raw_len * 3));
    u8 *check = arena_push_raw(&va, u8, raw_len);
    isize got = zlib_decompress(zbuf, zlen, check, raw_len, &va);
    if (got != raw_len || !mem_eq(check, raw, (usize)raw_len)) {
        nob_err("gen_i18n: zlib round-trip mismatch (got=%lld, want=%lld)\n", (i64)got, (i64)raw_len);
        arena_destroy(&va);
        return 0;
    }
    BaseI18n cat;
    if (!base_i18n_open_zlib(zbuf, zlen, raw_len, &va, &cat) ||
        base_i18n_key_count(&cat) != doc->row_count || base_i18n_locale_count(&cat) != doc->locale_count) {
        nob_err("gen_i18n: base_i18n_open_zlib validation failed\n");
        arena_destroy(&va);
        return 0;
    }
    for (i32 li = 0; li < doc->locale_count; ++li) {
        if (!str_eq(base_i18n_locale_code(&cat, li), doc->loc_code[li]) ||
            !str_eq(base_i18n_locale_name_en(&cat, li), doc->loc_name_en[li]) ||
            !str_eq(base_i18n_locale_name_native(&cat, li), doc->loc_name_native[li])) {
            nob_err("gen_i18n: locale metadata mismatch at %d\n", li);
            arena_destroy(&va);
            return 0;
        }
    }
    for (i32 ki = 0; ki < doc->row_count; ++ki) {
        for (i32 li = 0; li < doc->locale_count; ++li) {
            Str want = (doc->rows[ki].vals[li].len > 0) ? doc->rows[ki].vals[li] : doc->rows[ki].vals[0];
            if (!str_eq(base_i18n_str(&cat, li, (u32)ki), want)) {
                nob_err("gen_i18n: string mismatch at key %d locale %d\n", ki, li);
                arena_destroy(&va);
                return 0;
            }
        }
        u32 found_id = 0u;
        if (!base_i18n_find_key(&cat, doc->rows[ki].ctx, doc->rows[ki].vals[0], &found_id)) {
            nob_err("gen_i18n: hash lookup failed for key '%.*s'\n", (int)doc->rows[ki].key.len, doc->rows[ki].key.cdata);
            arena_destroy(&va);
            return 0;
        }
    }
    arena_destroy(&va);
    return 1;
}

static StrBuf gi18n_hdr_begin(char *buf, const char *csv_path) {
    StrBuf sb = sb_from_buf(buf, GI18N_OUT_CAP);
    sb_fmt(&sb, "#pragma once\n\n/* AUTO-GENERATED by tools/gen_i18n.c from %s — DO NOT EDIT. */\n\n", csv_path);
    sb_cstr(&sb, "#include \"base/base.h\"\n\n");
    return sb;
}

static b32 gi18n_write_ids(const char *csv_path, const char *out_path, const CsvDoc *doc) {
    char *buf = (char *)os_mem_alloc(GI18N_OUT_CAP);
    StrBuf sb = gi18n_hdr_begin(buf, csv_path);
    sb_cstr(&sb, "enum {\n");
    for (i32 i = 0; i < doc->row_count; ++i) {
        sb_cstr(&sb, "    I18N_KEY_");
        for (isize j = 0; j < doc->rows[i].key.len; ++j) sb_char(&sb, (char)ascii_upper(doc->rows[i].key.data[j]));
        sb_fmt(&sb, " = %d,\n", i);
    }
    sb_fmt(&sb, "    I18N_KEY_COUNT    = %d,\n    I18N_LOCALE_COUNT = %d,\n};\n", doc->row_count, doc->locale_count);
    b32 ok = (sb.len > 0 && sb.len < GI18N_OUT_CAP - 1) && nob_write_file(out_path, buf, sb.len);
    os_mem_free(buf);
    return ok;
}

static b32 gi18n_write_blob(const char *csv_path, const char *out_path, const u8 *zbuf, isize zlen, isize raw_len) {
    char *buf = (char *)os_mem_alloc(GI18N_OUT_CAP);
    StrBuf sb = gi18n_hdr_begin(buf, csv_path);
    sb_fmt(&sb, "enum {\n    NOTE_I18N_RAW_LEN  = %lld,\n    NOTE_I18N_ZLIB_LEN = %lld,\n};\n\n", (i64)raw_len, (i64)zlen);
    sb_cstr(&sb, "static const u8 kNoteI18nZlib[NOTE_I18N_ZLIB_LEN] = {\n");
    for (isize i = 0; i < zlen; ++i) {
        if ((i & 15) == 0) sb_cstr(&sb, "    ");
        sb_fmt(&sb, "0x%02Xu,", (u32)zbuf[i]);
        sb_cstr(&sb, ((i & 15) == 15 || i + 1 == zlen) ? "\n" : " ");
    }
    sb_cstr(&sb, "};\n");
    b32 ok = (sb.len > 0 && sb.len < GI18N_OUT_CAP - 1) && nob_write_file(out_path, buf, sb.len);
    os_mem_free(buf);
    return ok;
}

int main(int argc, char **argv) {
    const char *csv_path  = (argc >= 2 && argv[1][0]) ? argv[1] : "assets/i18n/translations.csv";
    const char *ids_path  = (argc >= 3 && argv[2][0]) ? argv[2] : "gen/i18n_ids.h";
    const char *blob_path = (argc >= 4 && argv[3][0]) ? argv[3] : "gen/i18n_blob.h";

    isize raw_csv_len = 0;
    char *raw_csv = nob_read_file(csv_path, &raw_csv_len);
    if (!raw_csv || raw_csv_len <= 0) {
        nob_err("gen_i18n: failed to read %s\n", csv_path);
        os_mem_free(raw_csv);
        return 1;
    }
    Arena arena = arena_create(MB(GI18N_ARENA_MB));
    CsvDoc doc;
    if (!gi18n_parse_csv(&arena, csv_path, (const u8 *)raw_csv, raw_csv_len, &doc)) {
        arena_destroy(&arena);
        os_mem_free(raw_csv);
        return 1;
    }
    isize ndi_len = 0;
    u8 *ndi_blob = gi18n_build_ndi2(&doc, &ndi_len);
    isize zlen = 0;
    u8 *zbuf = gi18n_zlib_compress(ndi_blob, ndi_len, &zlen);

    b32 ok = gi18n_self_verify(&doc, ndi_blob, ndi_len, zbuf, zlen);
    if (ok && !gi18n_write_ids(csv_path, ids_path, &doc)) {
        nob_err("gen_i18n: failed to write %s\n", ids_path);
        ok = 0;
    }
    if (ok && !gi18n_write_blob(csv_path, blob_path, zbuf, zlen, ndi_len)) {
        nob_err("gen_i18n: failed to write %s\n", blob_path);
        ok = 0;
    }
    if (ok) {
        f64 pct = (ndi_len > 0) ? (100.0 * (f64)zlen / (f64)ndi_len) : 100.0;
        nob_print("[GEN] %s + %s (%d keys, %d locales, %lld -> %lld bytes, %.1f%%)\n",
                  ids_path, blob_path, doc.row_count, doc.locale_count, (i64)ndi_len, (i64)zlen, pct);
        nob_print("[GEN] i18n coverage:");
        for (i32 li = 0; li < doc.locale_count; ++li) {
            nob_print(" %.*s=%d/%d", (int)doc.loc_code[li].len, doc.loc_code[li].cdata,
                      doc.loc_translated[li], doc.row_count);
        }
        nob_print("\n");
    }
    os_mem_free(zbuf);
    os_mem_free(ndi_blob);
    arena_destroy(&arena);
    os_mem_free(raw_csv);
    return ok ? 0 : 1;
}
