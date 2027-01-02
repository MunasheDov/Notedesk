/*
 * 32-bit Protected-Mode DOS (DJGPP / DPMI) Pure-C11 Font Engine:
 *   - Freestanding TrueType (head, hhea, maxp, loca, cmap 4/12, hmtx, kern, glyf
 *     simple & compound glyphs) quadratic Bezier anti-aliased scanline rasterizer
 *   - Compressed .ttf.z font loading via base/base_inflate.h
 *   - Built-in crisp 8x16 bitmap font fallback (ASCII 32..126) with bilinear scaling
 *   - Full OS_FontAtlas integration implementing base/base_os.h font & text metrics API
 *
 * Pure freestanding C11, zero libc headers, zero external dependencies, zero app-domain types.
 * Define OS_DOS_FONT_CORE_ONLY before including to test only the pure rasterizer core.
 */

#include "base/base_os.h"
#include "base/base_inflate.h"
#ifndef OS_DOS_FONT_CORE_ONLY
#include "platform/os_font_atlas.h"
#endif

enum {
    DTF_SFNT_HDR = 12, DTF_TBL_REC = 16, DTF_HEAD_MIN = 54, DTF_HHEA_MIN = 36, DTF_MAXP_MIN = 6,
    DTF_CMAP_HDR = 4, DTF_CMAP_REC = 8, DTF_CMAP_UNI = 0, DTF_CMAP_WIN = 3, DTF_WIN_BMP = 1,
    DTF_WIN_FULL = 10, DTF_CMAP_FMT4 = 4, DTF_CMAP_FMT12 = 12, DTF_CMAP12_HDR = 16, DTF_CMAP12_GRP = 12,
    DTF_CMAP4_MIN = 14, DTF_CMAP4_SEG = 6, DTF_CMAP4_END = 14, DTF_KERN_HDR = 4, DTF_KERN_SUB = 6,
    DTF_KERN_FMT0 = 8, DTF_KERN_PAIR = 6, DTF_HEAD_UPEM = 18, DTF_HEAD_LOCA = 50, DTF_HHEA_ASC = 4,
    DTF_HHEA_DESC = 6, DTF_HHEA_GAP = 8, DTF_HHEA_NHM = 34, DTF_MAXP_NGLYPH = 4, DTF_HMTX_BYTES = 4,
    DTF_GLYF_HDR = 10, DTF_GLYF_XMIN = 2, DTF_GLYF_YMIN = 4, DTF_GLYF_XMAX = 6, DTF_GLYF_YMAX = 8,
    DTF_FLG_ON = 0x01u, DTF_FLG_XSH = 0x02u, DTF_FLG_YSH = 0x04u, DTF_FLG_REP = 0x08u,
    DTF_FLG_XSAME = 0x10u, DTF_FLG_YSAME = 0x20u,
    DTF_CMP_WORDS = 0x0001u, DTF_CMP_XY = 0x0002u, DTF_CMP_SCALE = 0x0008u, DTF_CMP_MORE = 0x0020u,
    DTF_CMP_XYSC = 0x0040u, DTF_CMP_2X2 = 0x0080u, DTF_CMP_DEPTH = 4,
    DTF_MAX_CONT = 256, DTF_MAX_PTS = 2048, DTF_MAX_EDGES = 4096, DTF_MAX_XING = 128,
    DTF_BEZ_STEPS = 16, DTF_SUBSCAN_N = 4, DTF_GLYPH_MAX = 192,
    DTF_BM_W = 8, DTF_BM_H = 16, DTF_BM_CNT = 95, DTF_BM_FIRST = 32, DTF_BM_LAST = 126,
    DTF_BM_ASC_N = 13, DTF_BM_ASC_D = 16, DTF_BM_HALF = 8, DTF_BM_MIN_W = 4,
    DTF_BM_BOX_HBAR = 0x7Eu, DTF_BM_BOX_VBAR = 0x42u, DTF_U16_MAX = 0xFFFFu,
    DTF_PX_MIN = 8, DTF_PX_MAX = 72, DTF_PX_RANGE = DTF_PX_MAX - DTF_PX_MIN + 1,
    DTF_PATH_CAP = 512, DTF_CAND_MAX = 4, DTF_ZLIB_MAX_MB = 16,
    DTF_OFF_4 = 4, DTF_OFF_8 = 8, DTF_OFF_12 = 12, DTF_BYTE_3 = 3,
    DTF_ASC_FB_N = 4, DTF_ASC_FB_D = 5, DTF_LH_PAD = 3, DTF_KERN_CAP = 2048,
};

static const u32 DTF_MAGIC_TT      = 0x00010000u;
static const u32 DTF_MAGIC_MAC     = 0x74727565u;
static const f32 DTF_F2DOT14_INV   = 1.0f / 16384.0f;
static const f32 DTF_SUBSCAN_STEP  = 0.25f;
static const f32 DTF_SUBSCAN_HALF  = 0.125f;
static const f32 DTF_SUBPX_STEP    = 0.25f;
static const f32 DTF_TWO_F         = 2.0f;
static const f32 DTF_EDGE_EPS      = 1e-6f;
static const f32 DTF_ALPHA_MAX_F   = 255.0f;

static inline u32 dtf_tag(u8 a, u8 b, u8 c, u8 d) {
    return ((u32)a << 24) | ((u32)b << 16) | ((u32)c << 8) | (u32)d;
}
static inline u16 dtf_u16(const u8 *p) { return (u16)(((u32)p[0] << 8) | (u32)p[1]); }
static inline i16 dtf_i16(const u8 *p) { return (i16)dtf_u16(p); }
static inline u32 dtf_u32(const u8 *p) {
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[DTF_BYTE_3];
}

typedef struct {
    const u8 *data;
    isize len;
    b32 valid;
    i32 units_per_em, ascent, descent, line_gap, num_glyphs, num_hmetrics, loca_fmt;
    isize loca_off, loca_len, glyf_off, glyf_len, hmtx_off, hmtx_len;
    isize cmap4_off, cmap12_off, kern_off, kern_len;
} DosTtfFace;

typedef struct { f32 x0, y0, x1, y1; i32 dir; } DosTtfEdge;
typedef struct { f32 x, y; u8 on_curve; } DosTtfPt;
typedef struct { f32 m00, m01, m10, m11, tx, ty; } DosTtfXform;
typedef struct { f32 x; i32 dir; } DosTtfCross;
typedef struct { u8 *alpha; i32 w, h, left, top, adv_26_6; } DosRasterGlyph;

static b32 dos_ttf_find_table(const u8 *data, isize len, u32 tag, isize *out_off, isize *out_len) {
    if (!data || len < DTF_SFNT_HDR) return 0;
    u16 ntbl = dtf_u16(data + DTF_OFF_4);
    if ((isize)DTF_SFNT_HDR + (isize)ntbl * (isize)DTF_TBL_REC > len) return 0;
    for (u16 i = 0u; i < ntbl; ++i) {
        const u8 *rec = data + DTF_SFNT_HDR + (isize)i * DTF_TBL_REC;
        if (dtf_u32(rec) == tag) {
            u32 off = dtf_u32(rec + DTF_OFF_8);
            u32 tlen = dtf_u32(rec + DTF_OFF_12);
            if ((u64)off + (u64)tlen > (u64)len) return 0;
            *out_off = (isize)off;
            *out_len = (isize)tlen;
            return 1;
        }
    }
    return 0;
}

static b32 dos_ttf_init(DosTtfFace *f, const u8 *data, isize len) {
    mem_zero(f, sizeof(*f));
    if (!data || len < DTF_SFNT_HDR) return 0;
    u32 magic = dtf_u32(data);
    if (magic != DTF_MAGIC_TT && magic != DTF_MAGIC_MAC) return 0;
    isize head_o = 0, head_l = 0, hhea_o = 0, hhea_l = 0;
    isize maxp_o = 0, maxp_l = 0, cmap_o = 0, cmap_l = 0;
    if (!dos_ttf_find_table(data, len, dtf_tag('h', 'e', 'a', 'd'), &head_o, &head_l) || head_l < DTF_HEAD_MIN) return 0;
    if (!dos_ttf_find_table(data, len, dtf_tag('h', 'h', 'e', 'a'), &hhea_o, &hhea_l) || hhea_l < DTF_HHEA_MIN) return 0;
    if (!dos_ttf_find_table(data, len, dtf_tag('m', 'a', 'x', 'p'), &maxp_o, &maxp_l) || maxp_l < DTF_MAXP_MIN) return 0;
    if (!dos_ttf_find_table(data, len, dtf_tag('l', 'o', 'c', 'a'), &f->loca_off, &f->loca_len)) return 0;
    if (!dos_ttf_find_table(data, len, dtf_tag('g', 'l', 'y', 'f'), &f->glyf_off, &f->glyf_len)) return 0;
    if (!dos_ttf_find_table(data, len, dtf_tag('h', 'm', 't', 'x'), &f->hmtx_off, &f->hmtx_len)) return 0;
    if (!dos_ttf_find_table(data, len, dtf_tag('c', 'm', 'a', 'p'), &cmap_o, &cmap_l) || cmap_l < DTF_CMAP_HDR) return 0;
    (void)dos_ttf_find_table(data, len, dtf_tag('k', 'e', 'r', 'n'), &f->kern_off, &f->kern_len);

    f->data = data;
    f->len = len;
    f->units_per_em = (i32)dtf_u16(data + head_o + DTF_HEAD_UPEM);
    f->loca_fmt = (i32)dtf_i16(data + head_o + DTF_HEAD_LOCA);
    f->ascent = (i32)dtf_i16(data + hhea_o + DTF_HHEA_ASC);
    f->descent = (i32)dtf_i16(data + hhea_o + DTF_HHEA_DESC);
    f->line_gap = (i32)dtf_i16(data + hhea_o + DTF_HHEA_GAP);
    f->num_hmetrics = (i32)dtf_u16(data + hhea_o + DTF_HHEA_NHM);
    f->num_glyphs = (i32)dtf_u16(data + maxp_o + DTF_MAXP_NGLYPH);
    if (f->units_per_em <= 0 || f->num_glyphs <= 0 || f->num_hmetrics <= 0) return 0;

    u16 nsub = dtf_u16(data + cmap_o + 2);
    for (u16 i = 0u; i < nsub; ++i) {
        isize roff = cmap_o + DTF_CMAP_HDR + (isize)i * DTF_CMAP_REC;
        if (roff + DTF_CMAP_REC > len) break;
        u16 plat = dtf_u16(data + roff);
        u16 enc = dtf_u16(data + roff + 2);
        u64 sub_off64 = (u64)cmap_o + (u64)dtf_u32(data + roff + DTF_OFF_4);
        if (sub_off64 + 2u > (u64)len) continue;
        isize sub_off = (isize)sub_off64;
        u16 fmt = dtf_u16(data + sub_off);
        b32 is_uni = (plat == DTF_CMAP_UNI) ||
                     (plat == DTF_CMAP_WIN && (enc == DTF_WIN_BMP || enc == DTF_WIN_FULL));
        if (!is_uni) continue;
        if (fmt == DTF_CMAP_FMT4 && f->cmap4_off == 0) f->cmap4_off = sub_off;
        if (fmt == DTF_CMAP_FMT12 && f->cmap12_off == 0) f->cmap12_off = sub_off;
    }
    if (f->cmap4_off == 0 && f->cmap12_off == 0) return 0;
    f->valid = 1;
    return 1;
}

static u16 dos_ttf_find_glyph(const DosTtfFace *f, u32 cp) {
    if (!f || !f->valid) return 0u;
    if (f->cmap12_off > 0 && f->cmap12_off + DTF_CMAP12_HDR <= f->len) {
        u32 lo = 0u;
        u32 hi = dtf_u32(f->data + f->cmap12_off + DTF_OFF_12);
        while (lo < hi) {
            u32 mid = lo + ((hi - lo) >> 1);
            u64 goff64 = (u64)f->cmap12_off + (u64)DTF_CMAP12_HDR + (u64)mid * (u64)DTF_CMAP12_GRP;
            if (goff64 + (u64)DTF_CMAP12_GRP > (u64)f->len) break;
            isize goff = (isize)goff64;
            u32 sc = dtf_u32(f->data + goff);
            u32 ec = dtf_u32(f->data + goff + DTF_OFF_4);
            if (cp < sc) hi = mid;
            else if (cp > ec) lo = mid + 1u;
            else {
                u32 gid = dtf_u32(f->data + goff + DTF_OFF_8) + (cp - sc);
                return (gid < (u32)f->num_glyphs) ? (u16)gid : 0u;
            }
        }
    }
    if (f->cmap4_off > 0 && cp <= (u32)DTF_U16_MAX && f->cmap4_off + DTF_CMAP4_MIN <= f->len) {
        isize seg_cnt = (isize)(dtf_u16(f->data + f->cmap4_off + DTF_CMAP4_SEG) >> 1);
        isize end_a = f->cmap4_off + DTF_CMAP4_END;
        isize start_a = end_a + seg_cnt * 2 + 2;
        isize delta_a = start_a + seg_cnt * 2;
        isize range_a = delta_a + seg_cnt * 2;
        if (range_a + seg_cnt * 2 > f->len) return 0u;
        for (isize s = 0; s < seg_cnt; ++s) {
            if (cp > (u32)dtf_u16(f->data + end_a + s * 2)) continue;
            u16 sc = dtf_u16(f->data + start_a + s * 2);
            if (cp < (u32)sc) return 0u;
            i16 delta = dtf_i16(f->data + delta_a + s * 2);
            u16 roff = dtf_u16(f->data + range_a + s * 2);
            u16 gid = 0u;
            if (roff == 0u) gid = (u16)((i32)cp + (i32)delta);
            else {
                isize io = range_a + s * 2 + (isize)roff + (isize)(cp - (u32)sc) * 2;
                if (io + 2 <= f->len) {
                    u16 raw = dtf_u16(f->data + io);
                    if (raw != 0u) gid = (u16)((i32)raw + (i32)delta);
                }
            }
            return ((i32)gid < f->num_glyphs) ? gid : 0u;
        }
    }
    return 0u;
}

static void dos_ttf_hmetrics(const DosTtfFace *f, u16 gid, i32 *out_adv, i32 *out_lsb) {
    i32 adv = f->units_per_em / 2;
    i32 lsb = 0;
    if ((i32)gid < f->num_hmetrics) {
        isize off = f->hmtx_off + (isize)gid * DTF_HMTX_BYTES;
        if (off + DTF_HMTX_BYTES <= f->len) {
            adv = (i32)dtf_u16(f->data + off);
            lsb = (i32)dtf_i16(f->data + off + 2);
        }
    } else if (f->num_hmetrics > 0) {
        isize lo = f->hmtx_off + (isize)(f->num_hmetrics - 1) * DTF_HMTX_BYTES;
        if (lo + 2 <= f->len) adv = (i32)dtf_u16(f->data + lo);
        isize bo = f->hmtx_off + (isize)f->num_hmetrics * DTF_HMTX_BYTES +
                   (isize)((i32)gid - f->num_hmetrics) * 2;
        if (bo + 2 <= f->len) lsb = (i32)dtf_i16(f->data + bo);
    }
    if (out_adv) *out_adv = adv;
    if (out_lsb) *out_lsb = lsb;
}

static inline i32 dos_ttf_kern_funits(const DosTtfFace *f, u16 g0, u16 g1) {
    if (!f || !f->valid || f->kern_off <= 0 || f->kern_len < DTF_KERN_HDR + DTF_KERN_SUB) return 0;
    const u8 *k = f->data + f->kern_off;
    u16 ntbl = dtf_u16(k + 2);
    isize off = DTF_KERN_HDR;
    u32 target = ((u32)g0 << 16) | (u32)g1;
    for (u16 t = 0u; t < ntbl && off + DTF_KERN_SUB <= f->kern_len; ++t) {
        u16 slen = dtf_u16(k + off + 2);
        u16 cov = dtf_u16(k + off + DTF_OFF_4);
        if ((cov >> 8) == 0u && (cov & 1u) != 0u && off + DTF_KERN_SUB + DTF_KERN_FMT0 <= f->kern_len) {
            isize pb = off + DTF_KERN_SUB;
            u32 lo = 0u;
            u32 hi = (u32)dtf_u16(k + pb);
            while (lo < hi) {
                u32 mid = lo + ((hi - lo) >> 1);
                isize po = pb + DTF_KERN_FMT0 + (isize)mid * DTF_KERN_PAIR;
                if (po + DTF_KERN_PAIR > f->kern_len) break;
                u32 pair = dtf_u32(k + po);
                if (target < pair) hi = mid;
                else if (target > pair) lo = mid + 1u;
                else return (i32)dtf_i16(k + po + DTF_OFF_4);
            }
        }
        if (slen == 0u) break;
        off += (isize)slen;
    }
    return 0;
}

static b32 dos_ttf_glyph_range(const DosTtfFace *f, u16 gid, isize *out_off, isize *out_len) {
    if (!f || !f->valid || (i32)gid >= f->num_glyphs) return 0;
    u32 o0 = 0u;
    u32 o1 = 0u;
    if (f->loca_fmt == 0) {
        isize lo = f->loca_off + (isize)gid * 2;
        if (lo + DTF_OFF_4 > f->len) return 0;
        o0 = (u32)dtf_u16(f->data + lo) * 2u;
        o1 = (u32)dtf_u16(f->data + lo + 2) * 2u;
    } else {
        isize lo = f->loca_off + (isize)gid * DTF_OFF_4;
        if (lo + DTF_OFF_8 > f->len) return 0;
        o0 = dtf_u32(f->data + lo);
        o1 = dtf_u32(f->data + lo + DTF_OFF_4);
    }
    if (o1 <= o0 || (u64)o1 > (u64)f->glyf_len) return 0;
    *out_off = f->glyf_off + (isize)o0;
    *out_len = (isize)(o1 - o0);
    return 1;
}

static inline void dos_ttf_push_edge(DosTtfEdge *edges, i32 *ecnt, f32 x0, f32 y0, f32 x1, f32 y1) {
    if (*ecnt >= DTF_MAX_EDGES || f32_abs(y1 - y0) < DTF_EDGE_EPS) return;
    DosTtfEdge e = (y0 < y1) ? (DosTtfEdge){ x0, y0, x1, y1, 1 } : (DosTtfEdge){ x1, y1, x0, y0, -1 };
    edges[(*ecnt)++] = e;
}

static void dos_ttf_flatten_quad(DosTtfEdge *edges, i32 *ecnt,
                                 f32 x0, f32 y0, f32 cx, f32 cy, f32 x1, f32 y1) {
    f32 flat = f32_abs(x0 - DTF_TWO_F * cx + x1) + f32_abs(y0 - DTF_TWO_F * cy + y1);
    i32 steps = i32_clamp(1, 1 + (i32)(flat * DTF_TWO_F), DTF_BEZ_STEPS);
    f32 px = x0;
    f32 py = y0;
    f32 inv = 1.0f / (f32)steps;
    for (i32 i = 1; i <= steps; ++i) {
        f32 t = (f32)i * inv;
        f32 mt = 1.0f - t;
        f32 nx = mt * mt * x0 + DTF_TWO_F * mt * t * cx + t * t * x1;
        f32 ny = mt * mt * y0 + DTF_TWO_F * mt * t * cy + t * t * y1;
        dos_ttf_push_edge(edges, ecnt, px, py, nx, ny);
        px = nx;
        py = ny;
    }
}

static void dos_ttf_emit_contour(DosTtfEdge *edges, i32 *ecnt, const DosTtfPt *pts, i32 n) {
    if (n < 2) return;
    f32 sx = pts[0].on_curve ? pts[0].x : (pts[n - 1].on_curve ? pts[n - 1].x : (pts[n - 1].x + pts[0].x) * 0.5f);
    f32 sy = pts[0].on_curve ? pts[0].y : (pts[n - 1].on_curve ? pts[n - 1].y : (pts[n - 1].y + pts[0].y) * 0.5f);
    i32 start_idx = pts[0].on_curve ? 1 : 0;
    f32 px = sx;
    f32 py = sy;
    b32 has_ctrl = 0;
    f32 cx = 0.0f;
    f32 cy = 0.0f;
    for (i32 k = 0; k < n; ++k) {
        DosTtfPt cur = pts[(start_idx + k) % n];
        if (cur.on_curve) {
            if (has_ctrl) {
                dos_ttf_flatten_quad(edges, ecnt, px, py, cx, cy, cur.x, cur.y);
                has_ctrl = 0;
            } else {
                dos_ttf_push_edge(edges, ecnt, px, py, cur.x, cur.y);
            }
            px = cur.x;
            py = cur.y;
        } else {
            if (has_ctrl) {
                f32 mx = (cx + cur.x) * 0.5f;
                f32 my = (cy + cur.y) * 0.5f;
                dos_ttf_flatten_quad(edges, ecnt, px, py, cx, cy, mx, my);
                px = mx;
                py = my;
            }
            cx = cur.x;
            cy = cur.y;
            has_ctrl = 1;
        }
    }
    if (has_ctrl) dos_ttf_flatten_quad(edges, ecnt, px, py, cx, cy, sx, sy);
    else dos_ttf_push_edge(edges, ecnt, px, py, sx, sy);
}

static void dos_ttf_collect_edges(const DosTtfFace *f, u16 gid, DosTtfXform xf,
                                  i32 depth, Arena *scratch, DosTtfEdge *edges, i32 *ecnt) {
    if (depth > DTF_CMP_DEPTH) return;
    isize goff = 0;
    isize glen = 0;
    if (!dos_ttf_glyph_range(f, gid, &goff, &glen) || glen < DTF_GLYF_HDR) return;
    const u8 *g = f->data + goff;
    const u8 *gend = g + glen;
    i16 ncont = dtf_i16(g);

    if (ncont > 0 && ncont <= DTF_MAX_CONT) {
        const u8 *p = g + DTF_GLYF_HDR;
        if (p + (isize)ncont * 2 + 2 > gend) return;
        u16 end_pts[DTF_MAX_CONT];
        for (i32 c = 0; c < ncont; ++c) {
            end_pts[c] = dtf_u16(p);
            p += 2;
        }
        i32 npts = (i32)end_pts[ncont - 1] + 1;
        if (npts <= 0 || npts > DTF_MAX_PTS) return;
        p += 2 + (isize)dtf_u16(p);
        if (p > gend) return;

        ArenaTemp tmp = arena_temp_begin(scratch);
        u8 *flags = arena_push_raw(scratch, u8, npts);
        DosTtfPt *pts = arena_push_raw(scratch, DosTtfPt, npts);
        i32 fi = 0;
        while (fi < npts && p < gend) {
            u8 fl = *p++;
            flags[fi++] = fl;
            if ((fl & DTF_FLG_REP) != 0u && p < gend) {
                u8 rep = *p++;
                while (rep-- > 0u && fi < npts) flags[fi++] = fl;
            }
        }
        if (fi < npts) {
            arena_temp_end(tmp);
            return;
        }
        i32 x = 0;
        for (i32 i = 0; i < npts; ++i) {
            u8 fl = flags[i];
            if ((fl & DTF_FLG_XSH) != 0u && p < gend) {
                i32 dx = (i32)(*p++);
                x += ((fl & DTF_FLG_XSAME) != 0u) ? dx : -dx;
            } else if ((fl & DTF_FLG_XSAME) == 0u && p + 2 <= gend) {
                x += (i32)dtf_i16(p);
                p += 2;
            }
            pts[i].x = (f32)x;
            pts[i].on_curve = (fl & DTF_FLG_ON) ? 1u : 0u;
        }
        i32 y = 0;
        for (i32 i = 0; i < npts; ++i) {
            u8 fl = flags[i];
            if ((fl & DTF_FLG_YSH) != 0u && p < gend) {
                i32 dy = (i32)(*p++);
                y += ((fl & DTF_FLG_YSAME) != 0u) ? dy : -dy;
            } else if ((fl & DTF_FLG_YSAME) == 0u && p + 2 <= gend) {
                y += (i32)dtf_i16(p);
                p += 2;
            }
            f32 ox = pts[i].x;
            f32 oy = (f32)y;
            pts[i].x = xf.m00 * ox + xf.m01 * oy + xf.tx;
            pts[i].y = xf.m10 * ox + xf.m11 * oy + xf.ty;
        }
        i32 start = 0;
        for (i32 c = 0; c < ncont; ++c) {
            i32 end = (i32)end_pts[c];
            if (end >= start && end < npts) dos_ttf_emit_contour(edges, ecnt, pts + start, end - start + 1);
            start = end + 1;
        }
        arena_temp_end(tmp);
    } else if (ncont < 0) {
        const u8 *p = g + DTF_GLYF_HDR;
        b32 more = 1;
        while (more && p + DTF_OFF_4 <= gend) {
            u16 fl = dtf_u16(p);
            u16 cgid = dtf_u16(p + 2);
            p += DTF_OFF_4;
            i32 dx = 0;
            i32 dy = 0;
            if ((fl & DTF_CMP_WORDS) != 0u) {
                if (p + DTF_OFF_4 > gend) break;
                dx = (i32)dtf_i16(p);
                dy = (i32)dtf_i16(p + 2);
                p += DTF_OFF_4;
            } else {
                if (p + 2 > gend) break;
                dx = (i32)(i8)p[0];
                dy = (i32)(i8)p[1];
                p += 2;
            }
            f32 a = 1.0f;
            f32 b = 0.0f;
            f32 c = 0.0f;
            f32 d = 1.0f;
            if ((fl & DTF_CMP_SCALE) != 0u && p + 2 <= gend) {
                a = (f32)dtf_i16(p) * DTF_F2DOT14_INV;
                d = a;
                p += 2;
            } else if ((fl & DTF_CMP_XYSC) != 0u && p + DTF_OFF_4 <= gend) {
                a = (f32)dtf_i16(p) * DTF_F2DOT14_INV;
                d = (f32)dtf_i16(p + 2) * DTF_F2DOT14_INV;
                p += DTF_OFF_4;
            } else if ((fl & DTF_CMP_2X2) != 0u && p + DTF_OFF_8 <= gend) {
                a = (f32)dtf_i16(p) * DTF_F2DOT14_INV;
                b = (f32)dtf_i16(p + 2) * DTF_F2DOT14_INV;
                c = (f32)dtf_i16(p + DTF_OFF_4) * DTF_F2DOT14_INV;
                d = (f32)dtf_i16(p + DTF_HHEA_DESC) * DTF_F2DOT14_INV;
                p += DTF_OFF_8;
            }
            f32 fdx = ((fl & DTF_CMP_XY) != 0u) ? (f32)dx : 0.0f;
            f32 fdy = ((fl & DTF_CMP_XY) != 0u) ? (f32)dy : 0.0f;
            DosTtfXform sub = {
                xf.m00 * a + xf.m01 * c, xf.m00 * b + xf.m01 * d,
                xf.m10 * a + xf.m11 * c, xf.m10 * b + xf.m11 * d,
                xf.m00 * fdx + xf.m01 * fdy + xf.tx,
                xf.m10 * fdx + xf.m11 * fdy + xf.ty,
            };
            dos_ttf_collect_edges(f, cgid, sub, depth + 1, scratch, edges, ecnt);
            more = (fl & DTF_CMP_MORE) != 0u;
        }
    }
}

static b32 dos_ttf_rasterize_gid(const DosTtfFace *f, u16 gid, i32 px, i32 phase,
                                 Arena *scratch, u8 *dst_alpha, isize dst_cap, DosRasterGlyph *out) {
    mem_zero(out, sizeof(*out));
    if (!f || !f->valid || px <= 0) return 0;
    i32 adv_fu = 0;
    dos_ttf_hmetrics(f, gid, &adv_fu, 0);
    f32 scale = (f32)px / (f32)f->units_per_em;
    out->adv_26_6 = (i32)((f32)adv_fu * scale * (f32)OS_FONT_ADV_UNIT + 0.5f);

    isize goff = 0;
    isize glen = 0;
    if (!dos_ttf_glyph_range(f, gid, &goff, &glen) || glen < DTF_GLYF_HDR) return 1;

    const u8 *gh = f->data + goff;
    f32 shift_x = (f32)(phase & OS_FONT_PHASE_MASK) * DTF_SUBPX_STEP;
    i32 bx0 = (i32)f32_floor((f32)dtf_i16(gh + DTF_GLYF_XMIN) * scale + shift_x);
    i32 bx1 = (i32)f32_ceil((f32)dtf_i16(gh + DTF_GLYF_XMAX) * scale + shift_x);
    i32 by0 = (i32)f32_floor(-(f32)dtf_i16(gh + DTF_GLYF_YMAX) * scale);
    i32 by1 = (i32)f32_ceil(-(f32)dtf_i16(gh + DTF_GLYF_YMIN) * scale);
    i32 gw = i32_clamp(0, bx1 - bx0, DTF_GLYPH_MAX);
    i32 gh_px = i32_clamp(0, by1 - by0, DTF_GLYPH_MAX);
    if (gw <= 0 || gh_px <= 0 || (isize)gw * (isize)gh_px > dst_cap) return 1;

    ArenaTemp tmp = arena_temp_begin(scratch);
    DosTtfEdge *edges = arena_push_raw(scratch, DosTtfEdge, DTF_MAX_EDGES);
    f32 *row_cov = arena_push_raw(scratch, f32, gw);
    DosTtfCross *xs = arena_push_raw(scratch, DosTtfCross, DTF_MAX_XING);
    i32 ecnt = 0;
    DosTtfXform xf = { scale, 0.0f, 0.0f, -scale, shift_x - (f32)bx0, -(f32)by0 };
    dos_ttf_collect_edges(f, gid, xf, 0, scratch, edges, &ecnt);

    for (i32 py = 0; py < gh_px; ++py) {
        mem_zero(row_cov, (usize)gw * sizeof(f32));
        for (i32 s = 0; s < DTF_SUBSCAN_N; ++s) {
            f32 sy = (f32)py + (f32)s * DTF_SUBSCAN_STEP + DTF_SUBSCAN_HALF;
            i32 nxs = 0;
            for (i32 ei = 0; ei < ecnt && nxs < DTF_MAX_XING; ++ei) {
                const DosTtfEdge *e = &edges[ei];
                if (sy < e->y0 || sy >= e->y1) continue;
                f32 t = (sy - e->y0) / (e->y1 - e->y0);
                DosTtfCross cr = { e->x0 + t * (e->x1 - e->x0), e->dir };
                i32 pos = nxs++;
                while (pos > 0 && xs[pos - 1].x > cr.x) {
                    xs[pos] = xs[pos - 1];
                    pos--;
                }
                xs[pos] = cr;
            }
            i32 wind = 0;
            for (i32 k = 0; k + 1 < nxs; ++k) {
                wind += xs[k].dir;
                if (wind == 0) continue;
                f32 x0 = f32_clamp(0.0f, xs[k].x, (f32)gw);
                f32 x1 = f32_clamp(x0, xs[k + 1].x, (f32)gw);
                if (x1 <= x0) continue;
                i32 ix0 = (i32)f32_floor(x0);
                i32 ix1 = (i32)f32_floor(x1);
                if (ix0 == ix1) {
                    if (ix0 >= 0 && ix0 < gw) row_cov[ix0] += (x1 - x0) * DTF_SUBSCAN_STEP;
                } else {
                    if (ix0 >= 0 && ix0 < gw) row_cov[ix0] += ((f32)(ix0 + 1) - x0) * DTF_SUBSCAN_STEP;
                    for (i32 x = i32_max(0, ix0 + 1); x < i32_min(gw, ix1); ++x) row_cov[x] += DTF_SUBSCAN_STEP;
                    if (ix1 >= 0 && ix1 < gw) row_cov[ix1] += (x1 - (f32)ix1) * DTF_SUBSCAN_STEP;
                }
            }
        }
        u8 *dst_row = dst_alpha + (usize)py * (usize)gw;
        for (i32 x = 0; x < gw; ++x) {
            dst_row[x] = (u8)(f32_clamp(0.0f, row_cov[x], 1.0f) * DTF_ALPHA_MAX_F + 0.5f);
        }
    }
    arena_temp_end(tmp);
    out->alpha = dst_alpha;
    out->w = gw;
    out->h = gh_px;
    out->left = bx0;
    out->top = -by0;
    return 1;
}

/* ---- Built-in Crisp 8x16 Bitmap Font Fallback (ASCII 32..126, 2x u64/glyph) ---- */
static const u64 kDosFont8x16[DTF_BM_CNT][2] = {
    { 0x0000000000000000ull, 0x0000000000000000ull }, { 0x18183C3C18000000ull, 0x0000001818001818ull },
    { 0x0024666666000000ull, 0x0000000000000000ull }, { 0x367F363600000000ull, 0x00000036367F3636ull },
    { 0x386C6C1818000000ull, 0x000018183C66661Cull }, { 0x1830666600000000ull, 0x00000066660C1830ull },
    { 0x386C6C3800000000ull, 0x00000076DC666C38ull }, { 0x0018183000000000ull, 0x0000000000000000ull },
    { 0x3030180C00000000ull, 0x0000000C18303030ull }, { 0x0C0C183000000000ull, 0x00000030180C0C0Cull },
    { 0x3C66000000000000ull, 0x0000000000663CFFull }, { 0x1818000000000000ull, 0x000000000018187Eull },
    { 0x0000000000000000ull, 0x0030181818000000ull }, { 0x0000000000000000ull, 0x000000000000007Eull },
    { 0x0000000000000000ull, 0x0000001818000000ull }, { 0x0C06020000000000ull, 0x0000004060301818ull },
    { 0x7666663C00000000ull, 0x0000003C66666E7Eull }, { 0x1818381800000000ull, 0x0000007E18181818ull },
    { 0x0C66663C00000000ull, 0x0000007E66603018ull }, { 0x1C06663C00000000ull, 0x0000003C66660606ull },
    { 0x6C3C1C0C00000000ull, 0x0000001E0C0C7F6Cull }, { 0x7C60607E00000000ull, 0x0000003C66660606ull },
    { 0x7C60301C00000000ull, 0x0000003C66666666ull }, { 0x0C06667E00000000ull, 0x0000001818181818ull },
    { 0x3C66663C00000000ull, 0x0000003C66666666ull }, { 0x3E66663C00000000ull, 0x000000380C060606ull },
    { 0x1818000000000000ull, 0x0000001818000000ull }, { 0x1818000000000000ull, 0x0030181818000000ull },
    { 0x30180C0600000000ull, 0x000000060C183060ull }, { 0x7E00000000000000ull, 0x00000000007E0000ull },
    { 0x0C18306000000000ull, 0x0000006030180C06ull }, { 0x0C66663C00000000ull, 0x0000001818001818ull },
    { 0x6E66663C00000000ull, 0x0000003C60606E6Eull }, { 0x66663C1800000000ull, 0x0000006666667E66ull },
    { 0x7C66667C00000000ull, 0x0000007C66666666ull }, { 0x6060663C00000000ull, 0x0000003C66606060ull },
    { 0x6666667800000000ull, 0x0000007866666666ull }, { 0x7C60607E00000000ull, 0x0000007E60606060ull },
    { 0x7C60607E00000000ull, 0x0000006060606060ull }, { 0x6060663C00000000ull, 0x0000003E66666E60ull },
    { 0x7E66666600000000ull, 0x0000006666666666ull }, { 0x1818183C00000000ull, 0x0000003C18181818ull },
    { 0x0C0C0C1E00000000ull, 0x000000386C6C0C0Cull }, { 0x786C666600000000ull, 0x00000066666C786Cull },
    { 0x6060606000000000ull, 0x0000007E60606060ull }, { 0x7E7E666300000000ull, 0x0000006363636B6Bull },
    { 0x767E666600000000ull, 0x00000066666E7E66ull }, { 0x6666663C00000000ull, 0x0000003C66666666ull },
    { 0x7C66667C00000000ull, 0x0000006060606060ull }, { 0x6666663C00000000ull, 0x0000063C6E666666ull },
    { 0x7C66667C00000000ull, 0x00000066666C786Cull }, { 0x3C60663C00000000ull, 0x0000003C6606060Cull },
    { 0x1818187E00000000ull, 0x0000001818181818ull }, { 0x6666666600000000ull, 0x0000003C66666666ull },
    { 0x6666666600000000ull, 0x000000183C666666ull }, { 0x6B63636300000000ull, 0x00000063777F6B6Bull },
    { 0x183C666600000000ull, 0x00000066663C183Cull }, { 0x3C66666600000000ull, 0x0000001818181818ull },
    { 0x0C06067E00000000ull, 0x0000007E60301818ull }, { 0x3030303C00000000ull, 0x0000003C30303030ull },
    { 0x3060400000000000ull, 0x00000002060C1818ull }, { 0x0C0C0C3C00000000ull, 0x0000003C0C0C0C0Cull },
    { 0x00663C1800000000ull, 0x0000000000000000ull }, { 0x0000000000000000ull, 0x0000FF0000000000ull },
    { 0x000C183000000000ull, 0x0000000000000000ull }, { 0x063C000000000000ull, 0x0000003E66663E06ull },
    { 0x7C60606000000000ull, 0x0000007C66666666ull }, { 0x603C000000000000ull, 0x0000003C66606060ull },
    { 0x3E06060600000000ull, 0x0000003E66666666ull }, { 0x663C000000000000ull, 0x0000003C60607E66ull },
    { 0x7C30301C00000000ull, 0x0000003030303030ull }, { 0x663E000000000000ull, 0x003C063E66666666ull },
    { 0x7C60606000000000ull, 0x0000006666666666ull }, { 0x1800180000000000ull, 0x0000003C18181838ull },
    { 0x0C000C0000000000ull, 0x00386C0C0C0C0C1Cull }, { 0x6C60606000000000ull, 0x000000666C786C78ull },
    { 0x1818183800000000ull, 0x0000003C18181818ull }, { 0x7F76000000000000ull, 0x0000006B6B6B6B6Bull },
    { 0x667C000000000000ull, 0x0000006666666666ull }, { 0x663C000000000000ull, 0x0000003C66666666ull },
    { 0x667C000000000000ull, 0x0060607C66666666ull }, { 0x663E000000000000ull, 0x0006063E66666666ull },
    { 0x766C000000000000ull, 0x0000006060606060ull }, { 0x603E000000000000ull, 0x0000007C06063C60ull },
    { 0x7C30300000000000ull, 0x0000001C30303030ull }, { 0x6666000000000000ull, 0x0000003E66666666ull },
    { 0x6666000000000000ull, 0x000000183C666666ull }, { 0x6363000000000000ull, 0x000000367F6B6B63ull },
    { 0x6666000000000000ull, 0x00000066663C183Cull }, { 0x6666000000000000ull, 0x003C063E66666666ull },
    { 0x0C7E000000000000ull, 0x0000007E6030180Cull }, { 0x3018180E00000000ull, 0x0000000E18183070ull },
    { 0x1818181800000000ull, 0x0000001818181818ull }, { 0x0C18187000000000ull, 0x0000007018180C0Eull },
    { 0x0000DC7600000000ull, 0x0000000000000000ull },
};

static inline u8 dos_bm8x16_row(u32 cp, i32 row) {
    if (row < 0 || row >= DTF_BM_H) return 0u;
    if (cp >= DTF_BM_FIRST && cp <= DTF_BM_LAST) {
        u32 idx = cp - DTF_BM_FIRST;
        u64 w = (row < DTF_BM_HALF) ? kDosFont8x16[idx][0] : kDosFont8x16[idx][1];
        i32 shift = (row < DTF_BM_HALF) ? (row * DTF_BM_W) : ((row - DTF_BM_HALF) * DTF_BM_W);
        return (u8)((w >> (u32)shift) & BYTE_MASK);
    }
    if (row == DTF_OFF_4 || row == DTF_OFF_12) return (u8)DTF_BM_BOX_HBAR;
    if (row > DTF_OFF_4 && row < DTF_OFF_12) return (u8)DTF_BM_BOX_VBAR;
    return 0u;
}

static inline f32 dos_bm8x16_sample(u32 cp, i32 sx, i32 sy) {
    if (sx < 0 || sx >= DTF_BM_W || sy < 0 || sy >= DTF_BM_H) return 0.0f;
    return ((dos_bm8x16_row(cp, sy) & (1u << (u32)((DTF_BM_W - 1) - sx))) != 0u) ? 1.0f : 0.0f;
}

static b32 dos_bm8x16_rasterize(u32 cp, i32 px, u8 *dst_alpha, isize dst_cap, DosRasterGlyph *out) {
    mem_zero(out, sizeof(*out));
    i32 h = i32_clamp(DTF_PX_MIN, px, DTF_PX_MAX);
    i32 w = i32_max(DTF_BM_MIN_W, (h + 1) / 2);
    out->adv_26_6 = w << OS_FONT_ADV_SHIFT;
    if (cp == ASCII_SPACE) return 1;
    if ((isize)w * (isize)h > dst_cap) return 0;

    i32 asc = (h * DTF_BM_ASC_N) / DTF_BM_ASC_D;
    if (w == DTF_BM_W && h == DTF_BM_H) {
        for (i32 y = 0; y < h; ++y) {
            u8 bits = dos_bm8x16_row(cp, y);
            u8 *row = dst_alpha + (usize)y * (usize)w;
            for (i32 x = 0; x < w; ++x) {
                row[x] = ((bits & (1u << (u32)((DTF_BM_W - 1) - x))) != 0u) ? (u8)RGBA_MAX : 0u;
            }
        }
    } else {
        f32 sx_step = (f32)DTF_BM_W / (f32)w;
        f32 sy_step = (f32)DTF_BM_H / (f32)h;
        for (i32 y = 0; y < h; ++y) {
            f32 fy = ((f32)y + 0.5f) * sy_step - 0.5f;
            i32 y0 = (i32)f32_floor(fy);
            f32 wy = fy - (f32)y0;
            u8 *row = dst_alpha + (usize)y * (usize)w;
            for (i32 x = 0; x < w; ++x) {
                f32 fx = ((f32)x + 0.5f) * sx_step - 0.5f;
                i32 x0 = (i32)f32_floor(fx);
                f32 wx = fx - (f32)x0;
                f32 top = dos_bm8x16_sample(cp, x0, y0) * (1.0f - wx) + dos_bm8x16_sample(cp, x0 + 1, y0) * wx;
                f32 bot = dos_bm8x16_sample(cp, x0, y0 + 1) * (1.0f - wx) + dos_bm8x16_sample(cp, x0 + 1, y0 + 1) * wx;
                row[x] = (u8)(f32_clamp(0.0f, top + (bot - top) * wy, 1.0f) * DTF_ALPHA_MAX_F + 0.5f);
            }
        }
    }
    out->alpha = dst_alpha;
    out->w = w;
    out->h = h;
    out->left = 0;
    out->top = asc;
    return 1;
}

#ifndef OS_DOS_FONT_CORE_ONLY

typedef struct { OS_FontStyle style; i32 px; OS_FontAtlas atlas; } DosFontBucket;
typedef struct { DosTtfFace face; u8 *owned_buf; OS_FaceAsciiMetrics ascii_metrics; } DosLoadedFace;

static DosLoadedFace     g_dos_faces[OS_FONT_COUNT];
static DosLoadedFace     g_dos_fallback_cjk;
static DosFontBucket    *g_dos_buckets[OS_FONT_COUNT][DTF_PX_RANGE];
static char              g_dos_exe_dir[DTF_PATH_CAP];
static OS_FontRenderMode g_dos_render_mode = OS_FONT_RENDER_GRAYSCALE;
static const u8         *g_dos_embed_cjk_data = 0;
static usize             g_dos_embed_cjk_len = 0u;
static b32               g_dos_font_ready = 0;

void os_font_set_embedded_cjk(const u8 *data, usize len) {
    g_dos_embed_cjk_data = data;
    g_dos_embed_cjk_len = len;
}

static void dos_face_populate_ascii(DosLoadedFace *lf) {
    mem_zero(&lf->ascii_metrics, sizeof(lf->ascii_metrics));
    if (!lf->face.valid) return;
    lf->ascii_metrics.units_per_em = lf->face.units_per_em;
    u16 gids[OS_ASCII_GLYPH_CAP];
    for (i32 i = 0; i < OS_ASCII_GLYPH_CAP; ++i) {
        gids[i] = dos_ttf_find_glyph(&lf->face, (u32)(ASCII_SPACE + i));
        i32 adv = 0;
        dos_ttf_hmetrics(&lf->face, gids[i], &adv, 0);
        lf->ascii_metrics.adv_funits[i] = (u16)i32_clamp(0, adv, (i32)DTF_U16_MAX);
    }
    if (lf->face.kern_off > 0) {
        i32 kc = 0;
        for (i32 a = 0; a < OS_ASCII_GLYPH_CAP && kc < DTF_KERN_CAP; ++a) {
            if (gids[a] == 0u) continue;
            for (i32 b = 0; b < OS_ASCII_GLYPH_CAP && kc < DTF_KERN_CAP; ++b) {
                if (gids[b] == 0u) continue;
                i32 kv = dos_ttf_kern_funits(&lf->face, gids[a], gids[b]);
                if (kv != 0) {
                    lf->ascii_metrics.kern_left[kc] = (u8)a;
                    lf->ascii_metrics.kern_right[kc] = (u8)b;
                    lf->ascii_metrics.kern_funits[kc] = (i16)kv;
                    kc++;
                }
            }
        }
        lf->ascii_metrics.kern_count = kc;
    }
    lf->ascii_metrics.ready = 1;
}

static b32 dos_load_ttf_buffer(DosLoadedFace *lf, u8 *buf, isize len) {
    if (!buf || len <= 0) return 0;
    if (zlib_is_header(buf, len)) {
        ArenaTemp sc = scratch_begin(0, 0);
        isize cap = MB(DTF_ZLIB_MAX_MB);
        u8 *raw = (u8 *)os_mem_alloc((usize)cap);
        isize out_len = raw ? zlib_decompress(buf, len, raw, cap, sc.arena) : IDX_NONE;
        scratch_end(sc);
        os_mem_free(buf);
        if (out_len <= 0) {
            os_mem_free(raw);
            return 0;
        }
        buf = raw;
        len = out_len;
    }
    if (!dos_ttf_init(&lf->face, buf, len)) {
        os_mem_free(buf);
        return 0;
    }
    lf->owned_buf = buf;
    dos_face_populate_ascii(lf);
    return 1;
}

static b32 dos_load_bundled_ttf(DosLoadedFace *lf, const char *filename) {
    char cands[DTF_CAND_MAX][DTF_PATH_CAP];
    i32 n = 0;
    cstr_fmt(cands[n++], DTF_PATH_CAP, "assets/fonts/%s", filename);
    if (g_dos_exe_dir[0]) {
        cstr_fmt(cands[n++], DTF_PATH_CAP, "%s/assets/fonts/%s", g_dos_exe_dir, filename);
        cstr_fmt(cands[n++], DTF_PATH_CAP, "%s/../assets/fonts/%s", g_dos_exe_dir, filename);
    }
    for (i32 i = 0; i < n; ++i) {
        u8 *data = 0;
        isize len = 0;
        if (os_fs_read_file(cands[i], MB(DTF_ZLIB_MAX_MB), &data, &len) && data && len > 0) {
            if (dos_load_ttf_buffer(lf, data, len)) return 1;
        }
    }
    return 0;
}

static void dos_free_face(DosLoadedFace *lf) {
    if (lf->owned_buf) os_mem_free(lf->owned_buf);
    mem_zero(lf, sizeof(*lf));
}

void os_font_shutdown(void) {
    for (i32 s = 0; s < OS_FONT_COUNT; ++s) {
        for (i32 p = 0; p < DTF_PX_RANGE; ++p) {
            if (g_dos_buckets[s][p]) {
                os_font_atlas_free(&g_dos_buckets[s][p]->atlas);
                os_mem_free(g_dos_buckets[s][p]);
                g_dos_buckets[s][p] = 0;
            }
        }
        dos_free_face(&g_dos_faces[s]);
    }
    dos_free_face(&g_dos_fallback_cjk);
    g_dos_font_ready = 0;
}

void os_font_init(const char *exe_dir) {
    os_font_shutdown();
    if (exe_dir) cstr_copy_cstr(g_dos_exe_dir, DTF_PATH_CAP, exe_dir);
    if (!dos_load_bundled_ttf(&g_dos_faces[OS_FONT_REGULAR], "Arimo-Regular.ttf") &&
        !dos_load_bundled_ttf(&g_dos_faces[OS_FONT_REGULAR], "ARIMO.TTF") &&
        !dos_load_bundled_ttf(&g_dos_faces[OS_FONT_REGULAR], "ARIMO-~1.TTF")) {
        (void)dos_load_bundled_ttf(&g_dos_faces[OS_FONT_REGULAR], "Roboto-Regular.ttf");
    }
    if (!dos_load_bundled_ttf(&g_dos_faces[OS_FONT_BOLD], "Arimo-Bold.ttf") &&
        !dos_load_bundled_ttf(&g_dos_faces[OS_FONT_BOLD], "ARIMOB.TTF")) {
        (void)dos_load_bundled_ttf(&g_dos_faces[OS_FONT_BOLD], "Roboto-Bold.ttf");
    }
    if (!dos_load_bundled_ttf(&g_dos_faces[OS_FONT_MONO], "JetBrainsMono-Regular.ttf") &&
        !dos_load_bundled_ttf(&g_dos_faces[OS_FONT_MONO], "JBMONO.TTF")) {
        (void)dos_load_bundled_ttf(&g_dos_faces[OS_FONT_MONO], "JETBRA~1.TTF");
    }
    (void)dos_load_bundled_ttf(&g_dos_fallback_cjk, "DroidSansFallbackFull.ttf.z");
    if (!g_dos_fallback_cjk.face.valid && g_dos_embed_cjk_data && g_dos_embed_cjk_len > 0u) {
        u8 *copy = (u8 *)os_mem_alloc(g_dos_embed_cjk_len);
        if (copy) {
            mem_copy(copy, g_dos_embed_cjk_data, g_dos_embed_cjk_len);
            (void)dos_load_ttf_buffer(&g_dos_fallback_cjk, copy, (isize)g_dos_embed_cjk_len);
        }
    }
    g_dos_font_ready = 1;
}

b32 os_font_is_ready(void) { return g_dos_font_ready; }
b32 os_font_set_family(const char *family_name) {
    (void)family_name;
    return 0;
}
b32 os_font_set_mono_family(const char *family_name) {
    (void)family_name;
    return 0;
}
b32 os_font_set_code_family(const char *family_name) {
    (void)family_name;
    return 0;
}

isize os_font_list_families(OS_FontFamily *out_families, isize max_families) {
    isize n = 0;
    os_font_family_push_unique(out_families, &n, max_families, "Built-in VGA 8x16");
    if (g_dos_faces[OS_FONT_REGULAR].face.valid) os_font_family_push_unique(out_families, &n, max_families, "Arimo");
    if (g_dos_faces[OS_FONT_MONO].face.valid) os_font_family_push_unique(out_families, &n, max_families, "JetBrains Mono");
    return n;
}

void os_font_set_render_mode(OS_FontRenderMode mode) {
    g_dos_render_mode = (mode < OS_FONT_RENDER_COUNT) ? mode : OS_FONT_RENDER_GRAYSCALE;
}
OS_FontRenderMode os_font_get_render_mode(void) { return g_dos_render_mode; }
OS_FontRenderMode os_font_effective_render_mode(void) { return OS_FONT_RENDER_GRAYSCALE; }

OS_ScreenFontInfo os_font_screen_info(void) {
    OS_ScreenFontInfo info = { OS_FONT_RENDER_GRAYSCALE, OS_SCREEN_REASON_DEFAULT, 0, 0, 0 };
    return info;
}
void os_font_refresh_screen_info(void) {}

static const DosLoadedFace *dos_resolve_face(OS_FontStyle style) {
    if (style < OS_FONT_COUNT && g_dos_faces[style].face.valid) return &g_dos_faces[style];
    if ((style == OS_FONT_CODE || style == OS_FONT_MONO) && g_dos_faces[OS_FONT_MONO].face.valid) return &g_dos_faces[OS_FONT_MONO];
    if ((style == OS_FONT_BOLD_ITALIC || style == OS_FONT_BOLD) && g_dos_faces[OS_FONT_BOLD].face.valid) return &g_dos_faces[OS_FONT_BOLD];
    return g_dos_faces[OS_FONT_REGULAR].face.valid ? &g_dos_faces[OS_FONT_REGULAR] : 0;
}

static DosFontBucket *dos_get_bucket(OS_FontStyle style, i32 px) {
    if (style >= OS_FONT_COUNT) style = OS_FONT_REGULAR;
    px = i32_clamp(DTF_PX_MIN, px, DTF_PX_MAX);
    i32 idx = px - DTF_PX_MIN;
    DosFontBucket *b = g_dos_buckets[style][idx];
    if (b) return b;
    b = (DosFontBucket *)os_mem_calloc(1u, sizeof(DosFontBucket));
    if (!b) return 0;
    b->style = style;
    b->px = px;
    const DosLoadedFace *lf = dos_resolve_face(style);
    if (lf && lf->face.valid) {
        f32 sc = (f32)px / (f32)lf->face.units_per_em;
        i32 asc = i32_max(1, (i32)((f32)lf->face.ascent * sc + 0.5f));
        i32 desc = i32_max(1, (i32)((f32)(-lf->face.descent) * sc + 0.5f));
        i32 gap = i32_max(0, (i32)((f32)lf->face.line_gap * sc + 0.5f));
        b->atlas.page.metrics.ascent = asc;
        b->atlas.page.metrics.descent = desc;
        b->atlas.page.metrics.line_height = i32_max(px + DTF_LH_PAD, asc + desc + gap);
        os_font_atlas_apply_face_metrics(&b->atlas, &lf->ascii_metrics, px);
    } else {
        i32 asc = i32_max(1, (px * DTF_BM_ASC_N) / DTF_BM_ASC_D);
        i32 adv = i32_max(DTF_BM_MIN_W, (px + 1) / 2);
        b->atlas.page.metrics.ascent = asc;
        b->atlas.page.metrics.descent = i32_max(1, px - asc);
        b->atlas.page.metrics.line_height = px + DTF_LH_PAD;
        for (i32 i = 0; i < OS_ASCII_GLYPH_CAP; ++i) {
            b->atlas.page.ascii_adv[i] = (i16)adv;
            b->atlas.page.ascii_adv_26_6[i] = (i16)(adv << OS_FONT_ADV_SHIFT);
        }
        b->atlas.page_ready = 1;
    }
    g_dos_buckets[style][idx] = b;
    return b;
}

OS_FontMetrics os_font_metrics(OS_FontStyle style, i32 px) {
    DosFontBucket *b = dos_get_bucket(style, px);
    if (b) return b->atlas.page.metrics;
    i32 asc = i32_max(1, (px * DTF_ASC_FB_N) / DTF_ASC_FB_D);
    OS_FontMetrics m = { asc, i32_max(1, px - asc), px + DTF_LH_PAD };
    return m;
}

static OS_Glyph dos_rasterize_into_atlas(DosFontBucket *b, u32 cp, u8 phase) {
    OS_Glyph out;
    mem_zero(&out, sizeof(out));
    ArenaTemp sc = scratch_begin(0, 0);
    isize tmp_cap = (isize)DTF_GLYPH_MAX * (isize)DTF_GLYPH_MAX;
    u8 *tmp_buf = arena_push_raw(sc.arena, u8, tmp_cap);
    DosRasterGlyph rg;
    mem_zero(&rg, sizeof(rg));

    const DosLoadedFace *lf = dos_resolve_face(b->style);
    b32 ok = 0;
    if (lf && lf->face.valid) {
        u16 gid = dos_ttf_find_glyph(&lf->face, cp);
        if (gid != 0u) {
            ok = dos_ttf_rasterize_gid(&lf->face, gid, b->px, (i32)phase, sc.arena, tmp_buf, tmp_cap, &rg);
        } else if (g_dos_fallback_cjk.face.valid) {
            u16 cgid = dos_ttf_find_glyph(&g_dos_fallback_cjk.face, cp);
            if (cgid != 0u) ok = dos_ttf_rasterize_gid(&g_dos_fallback_cjk.face, cgid, b->px, (i32)phase, sc.arena, tmp_buf, tmp_cap, &rg);
        }
    }
    if (!ok) (void)dos_bm8x16_rasterize(cp, b->px, tmp_buf, tmp_cap, &rg);

    u8 *perm = 0;
    if (rg.alpha && rg.w > 0 && rg.h > 0) {
        u32 bytes = (u32)rg.w * (u32)rg.h;
        perm = os_font_atlas_alloc_glyph(&b->atlas, bytes);
        if (perm) mem_copy(perm, rg.alpha, (usize)bytes);
        else {
            rg.w = 0;
            rg.h = 0;
        }
    }
    scratch_end(sc);
    out.alpha = perm;
    out.w = rg.w;
    out.h = rg.h;
    out.left = rg.left;
    out.top = rg.top;
    out.adv_26_6 = i32_max(OS_FONT_ADV_UNIT, rg.adv_26_6);
    out.advance = i32_max(1, (out.adv_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT);
    out.format = OS_GLYPH_GRAY;
    return out;
}

OS_Glyph os_font_glyph_subpx(OS_FontStyle style, i32 px, u32 codepoint, i32 phase) {
    DosFontBucket *b = dos_get_bucket(style, px);
    if (!b) {
        OS_Glyph z;
        mem_zero(&z, sizeof(z));
        return z;
    }
    u8 ph = (u8)(phase & OS_FONT_PHASE_MASK);
    if (codepoint >= ASCII_SPACE && codepoint <= DTF_BM_LAST) {
        u32 idx = codepoint - ASCII_SPACE;
        if (b->atlas.page.ascii_subpx_ready[ph][idx]) return b->atlas.page.ascii_subpx[ph][idx];
        OS_Glyph g = dos_rasterize_into_atlas(b, codepoint, ph);
        os_font_atlas_store_ascii_glyph(&b->atlas, codepoint, ph, g);
        return g;
    }
    b32 hit = 0;
    OS_GlyphSlot *sl = os_font_atlas_lookup(&b->atlas, codepoint, ph, &hit);
    if (hit && sl) return os_font_slot_to_glyph(sl);
    OS_Glyph g = dos_rasterize_into_atlas(b, codepoint, ph);
    if (sl) {
        *sl = (OS_GlyphSlot){ codepoint, (u8 *)g.alpha, (i16)g.w, (i16)g.h, (i16)g.left,
                              (i16)g.top, (i16)g.advance, (i16)g.adv_26_6, ph, g.format, 1u };
    }
    return g;
}

OS_Glyph os_font_glyph(OS_FontStyle style, i32 px, u32 codepoint) {
    return os_font_glyph_subpx(style, px, codepoint, 0);
}

i32 os_font_kerning_26_6(OS_FontStyle style, i32 px, u32 prev_cp, u32 next_cp) {
    DosFontBucket *b = dos_get_bucket(style, px);
    if (!b) return 0;
    if (prev_cp >= ASCII_SPACE && prev_cp <= DTF_BM_LAST &&
        next_cp >= ASCII_SPACE && next_cp <= DTF_BM_LAST) {
        return (i32)b->atlas.page.ascii_kern_26_6[prev_cp - ASCII_SPACE][next_cp - ASCII_SPACE];
    }
    const DosLoadedFace *lf = dos_resolve_face(b->style);
    if (!lf || !lf->face.valid || lf->face.kern_off <= 0) return 0;
    u16 g0 = dos_ttf_find_glyph(&lf->face, prev_cp);
    u16 g1 = dos_ttf_find_glyph(&lf->face, next_cp);
    if (g0 == 0u || g1 == 0u) return 0;
    return os_font_scale_funits_26_6(dos_ttf_kern_funits(&lf->face, g0, g1), lf->face.units_per_em, b->px);
}

const OS_FontPage *os_font_page(OS_FontStyle style, i32 px) {
    DosFontBucket *b = dos_get_bucket(style, px);
    return b ? &b->atlas.page : 0;
}

b32 os_font_prewarm_step(OS_FontStyle style, i32 px, i32 max_glyphs) {
    DosFontBucket *b = dos_get_bucket(style, px);
    return b ? os_font_atlas_prewarm_step(&b->atlas, style, px, max_glyphs) : 0;
}

isize os_font_atlas_stats(OS_FontAtlasStat *out, isize cap) {
    isize n = 0;
    for (i32 s = 0; s < OS_FONT_COUNT; ++s) {
        for (i32 p = 0; p < DTF_PX_RANGE; ++p) {
            DosFontBucket *b = g_dos_buckets[s][p];
            if (!b) continue;
            if (out && n < cap) {
                u64 bcap = 0u;
                u64 bused = 0u;
                os_font_atlas_mem_stats(&b->atlas, (u64)sizeof(DosFontBucket), &bcap, &bused);
                out[n].style = (OS_FontStyle)s;
                out[n].px = b->px;
                out[n].bytes_cap = bcap;
                out[n].bytes_used = bused;
            }
            n++;
        }
    }
    return n;
}

i32 os_text_width(OS_FontStyle style, i32 px, Str text) {
    return os_font_atlas_text_width(style, px, text);
}

#endif /* !OS_DOS_FONT_CORE_ONLY */
