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
#include "base/base_inflate.h"

enum {
    GD_MAGIC         = 0x3153444Eu, /* "NDS1" */
    GD_HDR_BYTES     = 12,
    GD_MAX_WORD_LEN  = 63,
    GD_MAX_WORDS     = 200000,
    GD_LZ_WIN        = 32768,
    GD_LZ_HASH_BITS  = 15,
    GD_LZ_HASH_CAP   = 1 << GD_LZ_HASH_BITS,
    GD_LZ_MIN_LEN    = 3,
    GD_LZ_MAX_LEN    = 258,
    GD_LZ_CHAIN_LIM  = 128,
    GD_LZ_GOOD_LEN   = 32,
    GD_BLOCK_TOKS    = 65536,
    GD_HUFF_CAP      = 600,
    GD_LIT_BITS_MAX  = 15,
    GD_CLEN_BITS_MAX = 7,
    GD_OUT_HDR_CAP   = 2 * 1024 * 1024,
};

typedef struct {
    u32 off;
    u16 len;
} DictWord;

typedef struct {
    u16 sym;  /* literal byte (0..255) if dist == 0, else match length (3..258) */
    u16 dist; /* 0 = literal, 1..32768 = back-reference distance */
} DictTok;

typedef struct {
    u8   *dst;
    isize cap;
    isize pos;
    u64   acc;
    i32   nbits;
} DictBits;

/* ---- Little-Endian & Bitstream Writers ---- */

static void gd_put_u32_le(u8 *p, u32 v) {
    p[0] = (u8)(v & 0xFFu);
    p[1] = (u8)((v >> 8u) & 0xFFu);
    p[2] = (u8)((v >> 16u) & 0xFFu);
    p[3] = (u8)((v >> 24u) & 0xFFu);
}

static u32 gd_get_u32_le(const u8 *p) {
    return (u32)p[0] | ((u32)p[1] << 8u) | ((u32)p[2] << 16u) | ((u32)p[3] << 24u);
}

static void gd_bits_write(DictBits *b, u32 val, i32 cnt) {
    if (cnt <= 0) return;
    b->acc |= ((u64)val & ((1ull << (u32)cnt) - 1ull)) << (u32)b->nbits;
    b->nbits += cnt;
    while (b->nbits >= 8) {
        if (b->pos < b->cap) b->dst[b->pos++] = (u8)(b->acc & 0xFFu);
        b->acc >>= 8u;
        b->nbits -= 8;
    }
}

static void gd_bits_pad(DictBits *b) {
    if (b->nbits > 0 && b->pos < b->cap) {
        b->dst[b->pos++] = (u8)(b->acc & 0xFFu);
    }
    b->acc = 0ull;
    b->nbits = 0;
}

static u16 gd_reverse_bits(u32 code, i32 bits) {
    u32 out = 0u;
    for (i32 i = 0; i < bits; ++i) {
        out = (out << 1u) | (code & 1u);
        code >>= 1u;
    }
    return (u16)out;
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

/* ---- LZ77 Matcher (3-Byte Rolling Hash Chain with Lazy Lookahead) ---- */

static inline u32 gd_hash3(const u8 *p) {
    u32 v = ((u32)p[0] << 16u) | ((u32)p[1] << 8u) | (u32)p[2];
    return (v * 2654435761u) >> (32u - (u32)GD_LZ_HASH_BITS);
}

static void gd_match_best(const u8 *in, isize in_len, isize pos,
                          const i32 *head, const i32 *chain, i32 *out_ml, i32 *out_md) {
    *out_ml = 0;
    *out_md = 0;
    if (pos + GD_LZ_MIN_LEN > in_len) return;
    i32 max_len = (i32)isize_min((isize)GD_LZ_MAX_LEN, in_len - pos);
    i32 best_l = GD_LZ_MIN_LEN - 1;
    i32 best_d = 0;
    i32 cand = head[gd_hash3(in + pos)];
    for (i32 step = 0; cand >= 0 && step < GD_LZ_CHAIN_LIM; ++step) {
        isize dist = pos - (isize)cand;
        if (dist <= 0 || dist > GD_LZ_WIN) break;
        if (in[cand + best_l] == in[pos + best_l] &&
            in[cand] == in[pos] && in[cand + 1] == in[pos + 1] && in[cand + 2] == in[pos + 2]) {
            i32 ml = 3;
            while (ml < max_len && in[cand + ml] == in[pos + ml]) ml++;
            if (ml > best_l) {
                best_l = ml;
                best_d = (i32)dist;
                if (best_l >= max_len) break;
            }
        }
        cand = chain[cand];
    }
    if (best_l >= GD_LZ_MIN_LEN) {
        *out_ml = best_l;
        *out_md = best_d;
    }
}

static isize gd_lz77_scan(const u8 *in, isize in_len, DictTok *toks) {
    i32 *head = (i32 *)os_mem_alloc((usize)GD_LZ_HASH_CAP * sizeof(i32));
    i32 *chain = (i32 *)os_mem_alloc((usize)isize_max(1, in_len) * sizeof(i32));
    for (i32 i = 0; i < GD_LZ_HASH_CAP; ++i) head[i] = -1;

    isize nt = 0;
    for (isize pos = 0; pos < in_len;) {
        i32 ml = 0;
        i32 md = 0;
        gd_match_best(in, in_len, pos, head, chain, &ml, &md);
        if (pos + GD_LZ_MIN_LEN <= in_len) {
            u32 h = gd_hash3(in + pos);
            chain[pos] = head[h];
            head[h] = (i32)pos;
        }
        if (ml >= GD_LZ_MIN_LEN && ml < GD_LZ_GOOD_LEN && pos + 1 + GD_LZ_MIN_LEN <= in_len) {
            i32 nl = 0;
            i32 nd = 0;
            gd_match_best(in, in_len, pos + 1, head, chain, &nl, &nd);
            if (nl > ml + 1) {
                toks[nt++] = (DictTok){ (u16)in[pos], 0u };
                pos++;
                continue;
            }
        }
        if (ml >= GD_LZ_MIN_LEN) {
            toks[nt++] = (DictTok){ (u16)ml, (u16)md };
            for (i32 k = 1; k < ml && pos + k + GD_LZ_MIN_LEN <= in_len; ++k) {
                u32 h = gd_hash3(in + pos + k);
                chain[pos + k] = head[h];
                head[h] = (i32)(pos + k);
            }
            pos += (isize)ml;
        } else {
            toks[nt++] = (DictTok){ (u16)in[pos], 0u };
            pos++;
        }
    }

    os_mem_free(head);
    os_mem_free(chain);
    return nt;
}

/* ---- Min-Heap Length-Limited Canonical Huffman Builder ---- */

typedef struct {
    u64 weight;
    i32 node;
} HeapItem;

static void gd_heap_push(HeapItem *hp, i32 *n, HeapItem it) {
    i32 idx = (*n)++;
    hp[idx] = it;
    while (idx > 0) {
        i32 p = (idx - 1) / 2;
        if (hp[p].weight <= hp[idx].weight) break;
        HeapItem tmp = hp[p];
        hp[p] = hp[idx];
        hp[idx] = tmp;
        idx = p;
    }
}

static HeapItem gd_heap_pop(HeapItem *hp, i32 *n) {
    HeapItem top = hp[0];
    hp[0] = hp[--(*n)];
    i32 idx = 0;
    for (;;) {
        i32 l = idx * 2 + 1;
        i32 r = l + 1;
        i32 best = idx;
        if (l < *n && hp[l].weight < hp[best].weight) best = l;
        if (r < *n && hp[r].weight < hp[best].weight) best = r;
        if (best == idx) break;
        HeapItem tmp = hp[idx];
        hp[idx] = hp[best];
        hp[best] = tmp;
        idx = best;
    }
    return top;
}

static void gd_huff_lengths(const u32 *freq, i32 nsyms, i32 max_bits, u8 *lens) {
    mem_zero(lens, (usize)nsyms);
    HeapItem heap[GD_HUFF_CAP];
    i32 hsz = 0;
    i32 par[GD_HUFF_CAP];
    i32 last_active = -1;

    for (i32 i = 0; i < nsyms; ++i) {
        par[i] = -1;
        if (freq[i] > 0u) {
            gd_heap_push(heap, &hsz, (HeapItem){ (u64)freq[i], i });
            last_active = i;
        }
    }
    if (hsz == 0) return;
    if (hsz == 1) {
        lens[last_active] = 1u;
        return;
    }

    i32 next_node = nsyms;
    while (hsz > 1) {
        HeapItem a = gd_heap_pop(heap, &hsz);
        HeapItem b = gd_heap_pop(heap, &hsz);
        par[a.node] = next_node;
        par[b.node] = next_node;
        par[next_node] = -1;
        gd_heap_push(heap, &hsz, (HeapItem){ a.weight + b.weight, next_node });
        next_node++;
    }

    b32 clamped = 0;
    for (i32 i = 0; i < nsyms; ++i) {
        if (freq[i] == 0u) continue;
        i32 depth = 0;
        for (i32 cur = i; par[cur] >= 0; cur = par[cur]) depth++;
        if (depth > max_bits) {
            depth = max_bits;
            clamped = 1;
        }
        lens[i] = (u8)depth;
    }
    if (!clamped) return;

    u32 budget = 1u << (u32)max_bits;
    u32 used = 0u;
    for (i32 i = 0; i < nsyms; ++i) {
        if (lens[i] > 0u) used += 1u << (u32)(max_bits - (i32)lens[i]);
    }
    while (used > budget) {
        i32 victim = -1;
        for (i32 i = 0; i < nsyms; ++i) {
            if (lens[i] == 0u || lens[i] >= (u8)max_bits) continue;
            if (victim < 0 || lens[i] > lens[victim] ||
                (lens[i] == lens[victim] && freq[i] < freq[victim])) {
                victim = i;
            }
        }
        if (victim < 0) break;
        lens[victim]++;
        used -= 1u << (u32)(max_bits - (i32)lens[victim]);
    }
    while (used < budget) {
        i32 promote = -1;
        for (i32 i = 0; i < nsyms; ++i) {
            if (lens[i] <= 1u) continue;
            u32 delta = 1u << (u32)(max_bits - (i32)lens[i]);
            if (used + delta > budget) continue;
            if (promote < 0 || lens[i] < lens[promote] ||
                (lens[i] == lens[promote] && freq[i] > freq[promote])) {
                promote = i;
            }
        }
        if (promote < 0) break;
        used += 1u << (u32)(max_bits - (i32)lens[promote]);
        lens[promote]--;
    }
}

static void gd_huff_codes(const u8 *lens, i32 nsyms, u16 *codes) {
    u16 cnt[INF_MAX_BITS + 1];
    u16 base[INF_MAX_BITS + 1];
    mem_zero(cnt, sizeof(cnt));
    mem_zero(base, sizeof(base));
    for (i32 i = 0; i < nsyms; ++i) {
        if (lens[i] > 0u) cnt[lens[i]]++;
    }
    u32 acc = 0u;
    for (i32 b = 1; b <= INF_MAX_BITS; ++b) {
        acc = (acc + cnt[b - 1]) << 1u;
        base[b] = (u16)acc;
    }
    for (i32 i = 0; i < nsyms; ++i) {
        i32 l = (i32)lens[i];
        codes[i] = (l > 0) ? gd_reverse_bits(base[l]++, l) : 0u;
    }
}

/* ---- Multi-Block Deflate + Zlib Frame Encoder ---- */

static i32 gd_lookup_slot(i32 val, const u16 *bases, const u8 *extras, i32 n,
                          i32 sym_off, u32 *out_ex, i32 *out_eb) {
    i32 lo = 0;
    i32 hi = n - 1;
    while (lo < hi) {
        i32 mid = (lo + hi + 1) / 2;
        if (val >= (i32)bases[mid]) lo = mid;
        else hi = mid - 1;
    }
    *out_ex = (u32)(val - (i32)bases[lo]);
    *out_eb = (i32)extras[lo];
    return sym_off + lo;
}

static void gd_emit_block_body(DictBits *bw, const DictTok *toks, isize nt,
                               const u16 *lc, const u8 *ll, const u16 *dc, const u8 *dl) {
    const InfDeflateTables *tbl = inf_deflate_tables();
    for (isize i = 0; i < nt; ++i) {
        if (toks[i].dist == 0u) {
            u32 lit = toks[i].sym;
            gd_bits_write(bw, lc[lit], (i32)ll[lit]);
            continue;
        }
        u32 lex = 0u;
        i32 leb = 0;
        i32 ls = gd_lookup_slot((i32)toks[i].sym, tbl->len_base, tbl->len_extra,
                                INF_LEN_TABLE_COUNT, INF_LEN_SYM_BASE, &lex, &leb);
        gd_bits_write(bw, lc[ls], (i32)ll[ls]);
        if (leb > 0) gd_bits_write(bw, lex, leb);

        u32 dex = 0u;
        i32 deb = 0;
        i32 ds = gd_lookup_slot((i32)toks[i].dist, tbl->dist_base, tbl->dist_extra,
                                INF_DIST_VALID_MAX, 0, &dex, &deb);
        gd_bits_write(bw, dc[ds], (i32)dl[ds]);
        if (deb > 0) gd_bits_write(bw, dex, deb);
    }
    gd_bits_write(bw, lc[INF_EOB_SYM], (i32)ll[INF_EOB_SYM]);
}

static void gd_write_dyn_block(DictBits *bw, const DictTok *toks, isize nt, b32 is_final) {
    static const u8 kOrder[INF_CLEN_MAX] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15,
    };
    const InfDeflateTables *tbl = inf_deflate_tables();
    u32 lf[INF_LITLEN_VALID_MAX];
    u32 df[INF_DIST_VALID_MAX];
    mem_zero(lf, sizeof(lf));
    mem_zero(df, sizeof(df));
    lf[INF_EOB_SYM] = 1u;

    b32 has_dist = 0;
    for (isize i = 0; i < nt; ++i) {
        if (toks[i].dist == 0u) {
            lf[toks[i].sym]++;
        } else {
            u32 ex = 0u;
            i32 eb = 0;
            i32 ls = gd_lookup_slot((i32)toks[i].sym, tbl->len_base, tbl->len_extra,
                                    INF_LEN_TABLE_COUNT, INF_LEN_SYM_BASE, &ex, &eb);
            i32 ds = gd_lookup_slot((i32)toks[i].dist, tbl->dist_base, tbl->dist_extra,
                                    INF_DIST_VALID_MAX, 0, &ex, &eb);
            lf[ls]++;
            df[ds]++;
            has_dist = 1;
        }
    }
    if (!has_dist) df[0] = 1u;

    u8 ll[INF_LITLEN_VALID_MAX];
    u8 dl[INF_DIST_VALID_MAX];
    u16 lc[INF_LITLEN_VALID_MAX];
    u16 dc[INF_DIST_VALID_MAX];
    gd_huff_lengths(lf, INF_LITLEN_VALID_MAX, GD_LIT_BITS_MAX, ll);
    gd_huff_lengths(df, INF_DIST_VALID_MAX, GD_LIT_BITS_MAX, dl);
    gd_huff_codes(ll, INF_LITLEN_VALID_MAX, lc);
    gd_huff_codes(dl, INF_DIST_VALID_MAX, dc);

    i32 hlit = INF_LITLEN_VALID_MAX;
    while (hlit > INF_HLIT_BASE && ll[hlit - 1] == 0u) hlit--;
    i32 hdist = INF_DIST_VALID_MAX;
    while (hdist > INF_HDIST_BASE && dl[hdist - 1] == 0u) hdist--;

    u8 all[INF_ALL_LENS_MAX];
    mem_copy(all, ll, (usize)hlit);
    mem_copy(all + hlit, dl, (usize)hdist);
    i32 nall = hlit + hdist;

    u8 rsym[INF_ALL_LENS_MAX];
    u8 rext[INF_ALL_LENS_MAX];
    i32 rn = 0;
    u32 cf[INF_CLEN_MAX];
    mem_zero(cf, sizeof(cf));

    for (i32 i = 0; i < nall;) {
        u8 cur = all[i];
        i32 run = 1;
        while (i + run < nall && all[i + run] == cur) run++;
        i += run;
        if (cur == 0u) {
            while (run >= 11) {
                i32 chunk = i32_min(run, 138);
                rsym[rn] = 18u;
                rext[rn++] = (u8)(chunk - 11);
                cf[18]++;
                run -= chunk;
            }
            if (run >= 3) {
                rsym[rn] = 17u;
                rext[rn++] = (u8)(run - 3);
                cf[17]++;
                run = 0;
            }
        } else {
            rsym[rn] = cur;
            rext[rn++] = 0u;
            cf[cur]++;
            run--;
            while (run >= 3) {
                i32 chunk = i32_min(run, 6);
                rsym[rn] = 16u;
                rext[rn++] = (u8)(chunk - 3);
                cf[16]++;
                run -= chunk;
            }
        }
        while (run-- > 0) {
            rsym[rn] = cur;
            rext[rn++] = 0u;
            cf[cur]++;
        }
    }

    u8 cl[INF_CLEN_MAX];
    u16 cc[INF_CLEN_MAX];
    gd_huff_lengths(cf, INF_CLEN_MAX, GD_CLEN_BITS_MAX, cl);
    gd_huff_codes(cl, INF_CLEN_MAX, cc);
    i32 hclen = INF_CLEN_MAX;
    while (hclen > INF_HCLEN_BASE && cl[kOrder[hclen - 1]] == 0u) hclen--;

    gd_bits_write(bw, is_final ? 1u : 0u, 1);
    gd_bits_write(bw, INF_BTYPE_DYNAMIC, 2);
    gd_bits_write(bw, (u32)(hlit - INF_HLIT_BASE), INF_HLIT_BITS);
    gd_bits_write(bw, (u32)(hdist - INF_HDIST_BASE), INF_HDIST_BITS);
    gd_bits_write(bw, (u32)(hclen - INF_HCLEN_BASE), INF_HCLEN_BITS);
    for (i32 i = 0; i < hclen; ++i) {
        gd_bits_write(bw, cl[kOrder[i]], INF_CLEN_ELEM_BITS);
    }
    for (i32 i = 0; i < rn; ++i) {
        u8 s = rsym[i];
        gd_bits_write(bw, cc[s], (i32)cl[s]);
        if (s == 16u) gd_bits_write(bw, rext[i], 2);
        else if (s == 17u) gd_bits_write(bw, rext[i], 3);
        else if (s == 18u) gd_bits_write(bw, rext[i], 7);
    }
    gd_emit_block_body(bw, toks, nt, lc, ll, dc, dl);
}

static u8 *gd_zlib_encode(const u8 *raw, isize raw_len, isize *out_zlen) {
    DictTok *toks = (DictTok *)os_mem_alloc((usize)isize_max(1, raw_len) * sizeof(DictTok));
    isize nt = gd_lz77_scan(raw, raw_len, toks);

    isize dcap = raw_len + raw_len / 4 + 8192;
    u8 *zbuf = (u8 *)os_mem_alloc((usize)(INF_ZLIB_HDR_BYTES + dcap + INF_ZLIB_TRAIL_BYTES));
    zbuf[0] = 0x78u;
    zbuf[1] = 0xDAu; /* Deflate, 32K window, best compression flag (0x78DA % 31 == 0) */

    DictBits bw = { zbuf + INF_ZLIB_HDR_BYTES, dcap, 0, 0ull, 0 };
    if (nt <= 0) {
        gd_write_dyn_block(&bw, toks, 0, 1);
    } else {
        for (isize off = 0; off < nt; off += GD_BLOCK_TOKS) {
            isize chunk = isize_min((isize)GD_BLOCK_TOKS, nt - off);
            b32 last = (off + chunk >= nt) ? 1 : 0;
            gd_write_dyn_block(&bw, toks + off, chunk, last);
        }
    }
    gd_bits_pad(&bw);
    os_mem_free(toks);

    u32 adler = inf_adler32(raw, raw_len);
    u8 *tr = zbuf + INF_ZLIB_HDR_BYTES + bw.pos;
    tr[0] = (u8)((adler >> 24u) & 0xFFu);
    tr[1] = (u8)((adler >> 16u) & 0xFFu);
    tr[2] = (u8)((adler >> 8u) & 0xFFu);
    tr[3] = (u8)(adler & 0xFFu);
    *out_zlen = INF_ZLIB_HDR_BYTES + bw.pos + INF_ZLIB_TRAIL_BYTES;
    return zbuf;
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
    sb_cstr(&sb, "static const u8 kNoteSpellDictZlib[NOTE_SPELL_DICT_ZLIB_LEN] = {\n");
    for (isize i = 0; i < zlen; ++i) {
        if ((i & 15) == 0) sb_cstr(&sb, "    ");
        sb_fmt(&sb, "0x%02Xu,", (u32)zbuf[i]);
        sb_cstr(&sb, ((i & 15) == 15 || i + 1 == zlen) ? "\n" : " ");
    }
    sb_cstr(&sb, "};\n");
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
    u8 *zbuf = gd_zlib_encode(nds_buf, nds_len, &zlen);

    b32 ok = gd_self_verify((const u8 *)txt, words, word_count, nds_buf, nds_len, zbuf, zlen);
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
