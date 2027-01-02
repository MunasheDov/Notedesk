#pragma once

/*
 * tools/tool_zlib.h — Shared Zero-Dep RFC 1950 Zlib Encoder (LZ77 + Dynamic Huffman)
 * for NoteDesk build-time codegens (gen_dict, gen_i18n, gen_icon, gen_changelog, gen_help).
 */

#include "base/base_inflate.h"

enum {
    TZ_LZ_WIN        = 32768,
    TZ_LZ_HASH_BITS  = 15,
    TZ_LZ_HASH_CAP   = 1 << TZ_LZ_HASH_BITS,
    TZ_LZ_MIN_LEN    = 3,
    TZ_LZ_MAX_LEN    = 258,
    TZ_LZ_GOOD_LEN   = 32,
    TZ_LZ_CHAIN_LIM  = 128,
    TZ_BLOCK_TOKS    = 32768,
    TZ_LIT_BITS_MAX  = 15,
    TZ_CLEN_BITS_MAX = 7,
    TZ_HUFF_CAP      = 640,
};

typedef struct {
    u16 sym;
    u16 dist;
} TzTok;

typedef struct {
    u8   *buf;
    isize cap;
    isize pos;
    u64   bitbuf;
    i32   bitcnt;
} TzBits;

typedef struct {
    u64 weight;
    i32 node;
} TzHeapItem;

static inline void tz_bits_write(TzBits *bw, u32 val, i32 nbits) {
    if (nbits <= 0) return;
    bw->bitbuf |= ((u64)val & ((1ull << (u32)nbits) - 1ull)) << (u32)bw->bitcnt;
    bw->bitcnt += nbits;
    while (bw->bitcnt >= 8) {
        if (bw->pos < bw->cap) bw->buf[bw->pos++] = (u8)(bw->bitbuf & 0xFFu);
        bw->bitbuf >>= 8u;
        bw->bitcnt -= 8;
    }
}

static inline void tz_bits_pad(TzBits *bw) {
    if (bw->bitcnt > 0) {
        if (bw->pos < bw->cap) bw->buf[bw->pos++] = (u8)(bw->bitbuf & 0xFFu);
        bw->bitbuf = 0ull;
        bw->bitcnt = 0;
    }
}

static inline u16 tz_reverse_bits(u32 v, i32 nbits) {
    u32 r = 0u;
    for (i32 i = 0; i < nbits; ++i) {
        r = (r << 1u) | (v & 1u);
        v >>= 1u;
    }
    return (u16)r;
}

static inline u32 tz_hash3(const u8 *p) {
    u32 v = ((u32)p[0] << 16u) | ((u32)p[1] << 8u) | (u32)p[2];
    return (v * 2654435761u) >> (32u - (u32)TZ_LZ_HASH_BITS);
}

static void tz_match_best(const u8 *in, isize in_len, isize pos,
                          const i32 *head, const i32 *chain, i32 *out_ml, i32 *out_md) {
    *out_ml = 0;
    *out_md = 0;
    if (pos + TZ_LZ_MIN_LEN > in_len) return;
    i32 max_len = (i32)isize_min((isize)TZ_LZ_MAX_LEN, in_len - pos);
    i32 best_l = TZ_LZ_MIN_LEN - 1;
    i32 best_d = 0;
    i32 cand = head[tz_hash3(in + pos)];
    for (i32 step = 0; cand >= 0 && step < TZ_LZ_CHAIN_LIM; ++step) {
        isize dist = pos - (isize)cand;
        if (dist <= 0 || dist > TZ_LZ_WIN) break;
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
    if (best_l >= TZ_LZ_MIN_LEN) {
        *out_ml = best_l;
        *out_md = best_d;
    }
}

static isize tz_lz77_scan(const u8 *in, isize in_len, TzTok *toks) {
    i32 *head = (i32 *)os_mem_alloc((usize)TZ_LZ_HASH_CAP * sizeof(i32));
    i32 *chain = (i32 *)os_mem_alloc((usize)isize_max(1, in_len) * sizeof(i32));
    for (i32 i = 0; i < TZ_LZ_HASH_CAP; ++i) head[i] = -1;
    isize nt = 0;
    for (isize pos = 0; pos < in_len;) {
        i32 ml = 0, md = 0;
        tz_match_best(in, in_len, pos, head, chain, &ml, &md);
        if (pos + TZ_LZ_MIN_LEN <= in_len) {
            u32 h = tz_hash3(in + pos);
            chain[pos] = head[h];
            head[h] = (i32)pos;
        }
        if (ml >= TZ_LZ_MIN_LEN && ml < TZ_LZ_GOOD_LEN && pos + 1 + TZ_LZ_MIN_LEN <= in_len) {
            i32 nl = 0, nd = 0;
            tz_match_best(in, in_len, pos + 1, head, chain, &nl, &nd);
            if (nl > ml + 1) {
                toks[nt++] = (TzTok){ (u16)in[pos], 0u };
                pos++;
                continue;
            }
        }
        if (ml >= TZ_LZ_MIN_LEN) {
            toks[nt++] = (TzTok){ (u16)ml, (u16)md };
            for (i32 k = 1; k < ml && pos + k + TZ_LZ_MIN_LEN <= in_len; ++k) {
                u32 h = tz_hash3(in + pos + k);
                chain[pos + k] = head[h];
                head[h] = (i32)(pos + k);
            }
            pos += (isize)ml;
        } else {
            toks[nt++] = (TzTok){ (u16)in[pos], 0u };
            pos++;
        }
    }
    os_mem_free(head);
    os_mem_free(chain);
    return nt;
}

static void tz_heap_push(TzHeapItem *hp, i32 *n, TzHeapItem it) {
    i32 idx = (*n)++;
    hp[idx] = it;
    while (idx > 0) {
        i32 p = (idx - 1) / 2;
        if (hp[p].weight <= hp[idx].weight) break;
        TzHeapItem tmp = hp[p];
        hp[p] = hp[idx];
        hp[idx] = tmp;
        idx = p;
    }
}

static TzHeapItem tz_heap_pop(TzHeapItem *hp, i32 *n) {
    TzHeapItem top = hp[0];
    hp[0] = hp[--(*n)];
    i32 idx = 0;
    for (;;) {
        i32 l = idx * 2 + 1, r = l + 1, best = idx;
        if (l < *n && hp[l].weight < hp[best].weight) best = l;
        if (r < *n && hp[r].weight < hp[best].weight) best = r;
        if (best == idx) break;
        TzHeapItem tmp = hp[idx];
        hp[idx] = hp[best];
        hp[best] = tmp;
        idx = best;
    }
    return top;
}

static void tz_huff_lengths(const u32 *freq, i32 nsyms, i32 max_bits, u8 *lens) {
    mem_zero(lens, (usize)nsyms);
    TzHeapItem heap[TZ_HUFF_CAP];
    i32 hsz = 0, par[TZ_HUFF_CAP], last_active = -1;
    for (i32 i = 0; i < nsyms; ++i) {
        par[i] = -1;
        if (freq[i] > 0u) {
            tz_heap_push(heap, &hsz, (TzHeapItem){ (u64)freq[i], i });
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
        TzHeapItem a = tz_heap_pop(heap, &hsz);
        TzHeapItem b = tz_heap_pop(heap, &hsz);
        par[a.node] = next_node;
        par[b.node] = next_node;
        par[next_node] = -1;
        tz_heap_push(heap, &hsz, (TzHeapItem){ a.weight + b.weight, next_node });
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
    u32 budget = 1u << (u32)max_bits, used = 0u;
    for (i32 i = 0; i < nsyms; ++i) {
        if (lens[i] > 0u) used += 1u << (u32)(max_bits - (i32)lens[i]);
    }
    while (used > budget) {
        i32 victim = -1;
        for (i32 i = 0; i < nsyms; ++i) {
            if (lens[i] == 0u || lens[i] >= (u8)max_bits) continue;
            if (victim < 0 || lens[i] > lens[victim] || (lens[i] == lens[victim] && freq[i] < freq[victim])) victim = i;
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
            if (promote < 0 || lens[i] < lens[promote] || (lens[i] == lens[promote] && freq[i] > freq[promote])) promote = i;
        }
        if (promote < 0) break;
        used += 1u << (u32)(max_bits - (i32)lens[promote]);
        lens[promote]--;
    }
}

static void tz_huff_codes(const u8 *lens, i32 nsyms, u16 *codes) {
    u16 cnt[INF_MAX_BITS + 1], base[INF_MAX_BITS + 1];
    mem_zero(cnt, sizeof(cnt));
    mem_zero(base, sizeof(base));
    for (i32 i = 0; i < nsyms; ++i) if (lens[i] > 0u) cnt[lens[i]]++;
    u32 acc = 0u;
    for (i32 b = 1; b <= INF_MAX_BITS; ++b) {
        acc = (acc + cnt[b - 1]) << 1u;
        base[b] = (u16)acc;
    }
    for (i32 i = 0; i < nsyms; ++i) {
        i32 l = (i32)lens[i];
        codes[i] = (l > 0) ? tz_reverse_bits(base[l]++, l) : 0u;
    }
}

static i32 tz_lookup_slot(i32 val, const u16 *bases, const u8 *extras, i32 n,
                          i32 sym_off, u32 *out_ex, i32 *out_eb) {
    i32 lo = 0, hi = n - 1;
    while (lo < hi) {
        i32 mid = (lo + hi + 1) / 2;
        if (val >= (i32)bases[mid]) lo = mid;
        else hi = mid - 1;
    }
    *out_ex = (u32)(val - (i32)bases[lo]);
    *out_eb = (i32)extras[lo];
    return sym_off + lo;
}

static void tz_write_dyn_block(TzBits *bw, const TzTok *toks, isize nt, b32 is_final) {
    static const u8 kOrder[INF_CLEN_MAX] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15,
    };
    const InfDeflateTables *tbl = inf_deflate_tables();
    u32 lf[INF_LITLEN_VALID_MAX], df[INF_DIST_VALID_MAX];
    mem_zero(lf, sizeof(lf));
    mem_zero(df, sizeof(df));
    lf[INF_EOB_SYM] = 1u;
    b32 has_dist = 0;
    for (isize i = 0; i < nt; ++i) {
        if (toks[i].dist == 0u) lf[toks[i].sym]++;
        else {
            u32 ex = 0u;
            i32 eb = 0;
            lf[tz_lookup_slot((i32)toks[i].sym, tbl->len_base, tbl->len_extra, INF_LEN_TABLE_COUNT, INF_LEN_SYM_BASE, &ex, &eb)]++;
            df[tz_lookup_slot((i32)toks[i].dist, tbl->dist_base, tbl->dist_extra, INF_DIST_VALID_MAX, 0, &ex, &eb)]++;
            has_dist = 1;
        }
    }
    if (!has_dist) df[0] = 1u;
    u8 ll[INF_LITLEN_VALID_MAX], dl[INF_DIST_VALID_MAX];
    u16 lc[INF_LITLEN_VALID_MAX], dc[INF_DIST_VALID_MAX];
    tz_huff_lengths(lf, INF_LITLEN_VALID_MAX, TZ_LIT_BITS_MAX, ll);
    tz_huff_lengths(df, INF_DIST_VALID_MAX, TZ_LIT_BITS_MAX, dl);
    tz_huff_codes(ll, INF_LITLEN_VALID_MAX, lc);
    tz_huff_codes(dl, INF_DIST_VALID_MAX, dc);
    i32 hlit = INF_LITLEN_VALID_MAX;
    while (hlit > INF_HLIT_BASE && ll[hlit - 1] == 0u) hlit--;
    i32 hdist = INF_DIST_VALID_MAX;
    while (hdist > INF_HDIST_BASE && dl[hdist - 1] == 0u) hdist--;
    u8 all[INF_ALL_LENS_MAX], rsym[INF_ALL_LENS_MAX], rext[INF_ALL_LENS_MAX];
    mem_copy(all, ll, (usize)hlit);
    mem_copy(all + hlit, dl, (usize)hdist);
    i32 nall = hlit + hdist, rn = 0;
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
    tz_huff_lengths(cf, INF_CLEN_MAX, TZ_CLEN_BITS_MAX, cl);
    tz_huff_codes(cl, INF_CLEN_MAX, cc);
    i32 hclen = INF_CLEN_MAX;
    while (hclen > INF_HCLEN_BASE && cl[kOrder[hclen - 1]] == 0u) hclen--;
    tz_bits_write(bw, is_final ? 1u : 0u, 1);
    tz_bits_write(bw, INF_BTYPE_DYNAMIC, 2);
    tz_bits_write(bw, (u32)(hlit - INF_HLIT_BASE), INF_HLIT_BITS);
    tz_bits_write(bw, (u32)(hdist - INF_HDIST_BASE), INF_HDIST_BITS);
    tz_bits_write(bw, (u32)(hclen - INF_HCLEN_BASE), INF_HCLEN_BITS);
    for (i32 i = 0; i < hclen; ++i) tz_bits_write(bw, cl[kOrder[i]], INF_CLEN_ELEM_BITS);
    for (i32 i = 0; i < rn; ++i) {
        u8 s = rsym[i];
        tz_bits_write(bw, cc[s], (i32)cl[s]);
        if (s == 16u) tz_bits_write(bw, rext[i], 2);
        else if (s == 17u) tz_bits_write(bw, rext[i], 3);
        else if (s == 18u) tz_bits_write(bw, rext[i], 7);
    }
    for (isize i = 0; i < nt; ++i) {
        if (toks[i].dist == 0u) {
            u32 lit = toks[i].sym;
            tz_bits_write(bw, lc[lit], (i32)ll[lit]);
        } else {
            u32 lex = 0u, dex = 0u;
            i32 leb = 0, deb = 0;
            i32 ls = tz_lookup_slot((i32)toks[i].sym, tbl->len_base, tbl->len_extra, INF_LEN_TABLE_COUNT, INF_LEN_SYM_BASE, &lex, &leb);
            tz_bits_write(bw, lc[ls], (i32)ll[ls]);
            if (leb > 0) tz_bits_write(bw, lex, leb);
            i32 ds = tz_lookup_slot((i32)toks[i].dist, tbl->dist_base, tbl->dist_extra, INF_DIST_VALID_MAX, 0, &dex, &deb);
            tz_bits_write(bw, dc[ds], (i32)dl[ds]);
            if (deb > 0) tz_bits_write(bw, dex, deb);
        }
    }
    tz_bits_write(bw, lc[INF_EOB_SYM], (i32)ll[INF_EOB_SYM]);
}

static inline u8 *tool_zlib_encode_and_verify_ex(const u8 *raw, isize raw_len, isize block_toks,
                                                 isize *out_zlen) {
    isize btoks = (block_toks > 0) ? block_toks : (isize)TZ_BLOCK_TOKS;
    TzTok *toks = (TzTok *)os_mem_alloc((usize)isize_max(1, raw_len) * sizeof(TzTok));
    isize nt = tz_lz77_scan(raw, raw_len, toks);
    isize dcap = raw_len + raw_len / 4 + 8192;
    u8 *zbuf = (u8 *)os_mem_alloc((usize)(INF_ZLIB_HDR_BYTES + dcap + INF_ZLIB_TRAIL_BYTES));
    zbuf[0] = 0x78u;
    zbuf[1] = 0xDAu;
    TzBits bw = { zbuf + INF_ZLIB_HDR_BYTES, dcap, 0, 0ull, 0 };
    if (nt <= 0) {
        tz_write_dyn_block(&bw, toks, 0, 1);
    } else {
        for (isize off = 0; off < nt; off += btoks) {
            isize chunk = isize_min(btoks, nt - off);
            tz_write_dyn_block(&bw, toks + off, chunk, (off + chunk >= nt) ? 1 : 0);
        }
    }
    tz_bits_pad(&bw);
    os_mem_free(toks);
    u32 adler = inf_adler32(raw, raw_len);
    u8 *tr = zbuf + INF_ZLIB_HDR_BYTES + bw.pos;
    tr[0] = (u8)((adler >> 24u) & 0xFFu);
    tr[1] = (u8)((adler >> 16u) & 0xFFu);
    tr[2] = (u8)((adler >> 8u) & 0xFFu);
    tr[3] = (u8)(adler & 0xFFu);
    isize zlen = INF_ZLIB_HDR_BYTES + bw.pos + INF_ZLIB_TRAIL_BYTES;

    Arena va = arena_create(isize_max(KB(256), raw_len * 2 + KB(128)));
    u8 *dec = arena_push_raw(&va, u8, isize_max(1, raw_len));
    isize got = zlib_decompress(zbuf, zlen, dec, raw_len, &va);
    b32 ok = (got == raw_len && (raw_len == 0 || mem_eq(dec, raw, (usize)raw_len))) ? 1 : 0;
    arena_destroy(&va);
    if (!ok) {
        os_mem_free(zbuf);
        if (out_zlen) *out_zlen = 0;
        return 0;
    }
    if (out_zlen) *out_zlen = zlen;
    return zbuf;
}

static inline u8 *tool_zlib_encode_and_verify(const u8 *raw, isize raw_len, isize *out_zlen) {
    return tool_zlib_encode_and_verify_ex(raw, raw_len, TZ_BLOCK_TOKS, out_zlen);
}

static inline void tool_emit_u8_array_sz(StrBuf *sb, const char *name, const char *size_expr,
                                         const u8 *data, isize len) {
    if (size_expr && size_expr[0]) {
        sb_fmt(sb, "static const u8 %s[%s] = {\n", name, size_expr);
    } else {
        sb_fmt(sb, "static const u8 %s[%lld] = {\n", name, (i64)isize_max(1, len));
    }
    for (isize i = 0; i < len; ++i) {
        if ((i & 15) == 0) sb_cstr(sb, "    ");
        sb_fmt(sb, "0x%02Xu,", (u32)data[i]);
        sb_cstr(sb, ((i & 15) == 15 || i + 1 == len) ? "\n" : " ");
    }
    if (len == 0) sb_cstr(sb, "    0x00u\n");
    sb_cstr(sb, "};\n\n");
}

static inline void tool_emit_u8_array(StrBuf *sb, const char *name, const u8 *data, isize len) {
    tool_emit_u8_array_sz(sb, name, 0, data, len);
}
