#pragma once

/*
 * app/note_dot_preview.h — Pure-C11 Graphviz (.dot / .gv) Parser, Sugiyama Layout & Renderer.
 *
 * Parses digraph/graph/strict/subgraph, rankdir=LR|TB|RL|BT, node & edge attributes,
 * edge chains (a -> b -> c / a -- b), computes a deterministic cycle-safe layered layout
 * with 2-pass barycenter crossing reduction, and renders crisp nodes, curved edges,
 * arrowheads, and labels onto a SwCanvas.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_ui.h"
#include "app/note_handles.h"
#include "app/note_svg_preview.h"

enum {
    DOT_MAX_NODES       = 160,   DOT_MAX_EDGES      = 400,   DOT_MAX_INPUT      = 512 * 1024,
    DOT_ID_CAP          = 64,    DOT_LABEL_CAP      = 80,    DOT_EDGE_LBL_CAP   = 48,
    DOT_TOK_CAP         = 256,   DOT_BARY_PASSES    = 2,     DOT_CURVE_SEGS     = 10,
    DOT_ELLIPSE_SEGS    = 28,    DOT_BOX_CORNER_N   = 3,     DOT_DIAMOND_VERTS  = 4,
    DOT_GRID_STEP       = 24,    DOT_FIT_PAD_PX     = 24,    DOT_NODE_FONT_PX   = 13,
    DOT_EDGE_FONT_PX    = 10,    DOT_MIN_FONT_PX    = 8,     DOT_MAX_FONT_PX    = 16,
    DOT_NODE_MIN_W      = 72,    DOT_NODE_MIN_H     = 34,    DOT_NODE_MAX_W     = 210,
    DOT_ELLIPSE_MIN_W   = 84,    DOT_ELLIPSE_MIN_H  = 40,    DOT_CIRCLE_MIN_D   = 46,
    DOT_DIAMOND_MIN_W   = 96,    DOT_DIAMOND_MIN_H  = 54,    DOT_PLAIN_MIN_W    = 40,
    DOT_PLAIN_MIN_H     = 26,    DOT_NODE_PAD_X     = 24,    DOT_ELLIPSE_PAD_X  = 36,
    DOT_DIAMOND_PAD_X   = 48,    DOT_PLAIN_PAD_X    = 12,    DOT_NODE_GAP       = 28,
    DOT_RANK_GAP        = 58,    DOT_SEG_BUF_CAP    = 48,    DOT_LUMA_R         = 77,
    DOT_LUMA_G          = 150,   DOT_LUMA_B         = 29,    DOT_LUMA_SHIFT     = 8,
    DOT_LUMA_MID        = 136,
    DOT_BG_DARK         = 0x1E2026u, DOT_GRID_DARK      = 0x2B2F3Au,
    DOT_BG_LIGHT        = 0xF7F8FAu, DOT_GRID_LIGHT     = 0xE2E5ECu,
    DOT_NODE_FILL_DARK  = 0x2A2F3Bu, DOT_NODE_BDR_DARK  = 0x6B82A8u, DOT_NODE_TXT_DARK  = 0xE8ECF4u,
    DOT_NODE_FILL_LIGHT = 0xFFFFFFu, DOT_NODE_BDR_LIGHT = 0x4A638Au, DOT_NODE_TXT_LIGHT = 0x1C2230u,
    DOT_EDGE_DARK       = 0x8E9BB3u, DOT_EDGE_LIGHT     = 0x56647Au,
};

static const f32 DOT_MAX_ZOOM        = 1.25f;
static const f32 DOT_BOX_RADIUS      = 6.0f;
static const f32 DOT_DIAMOND_RATIO   = 0.56f;
static const f32 DOT_ARROW_LEN       = 10.0f;
static const f32 DOT_ARROW_LEN_MIN   = 6.0f;
static const f32 DOT_ARROW_LEN_MAX   = 14.0f;
static const f32 DOT_ARROW_HALF_W    = 4.5f;
static const f32 DOT_ARROW_W_MIN     = 3.0f;
static const f32 DOT_ARROW_W_MAX     = 7.0f;
static const f32 DOT_CURVE_BIDIR_OFF = 22.0f;
static const f32 DOT_CURVE_SKIP_OFF  = 28.0f;
static const f32 DOT_LOOP_OFF        = 34.0f;
static const f32 DOT_BORDER_W        = 1.6f;
static const f32 DOT_BORDER_MAX      = 3.0f;
static const f32 DOT_EDGE_W          = 1.5f;
static const f32 DOT_EDGE_MAX        = 2.5f;
static const f32 DOT_QUARTER         = 0.25f;
static const f32 DOT_INF_K           = 1000000.0f;

typedef u8 DotShape;
enum {
    DOT_SHAPE_NONE = 0, DOT_SHAPE_ELLIPSE = 1, DOT_SHAPE_BOX = 2,
    DOT_SHAPE_CIRCLE = 3, DOT_SHAPE_DIAMOND = 4, DOT_SHAPE_PLAINTEXT = 5,
};

enum {
    DOT_EDGE_F_DIRECTED = 1u << 0,
    DOT_EDGE_F_HAS_COL  = 1u << 1,
};

typedef u8 DotRankDir;
enum { DOT_DIR_TB = 0, DOT_DIR_LR = 1, DOT_DIR_BT = 2, DOT_DIR_RL = 3 };

typedef struct {
    i32 node_count, edge_count, rank_count;
    b32 is_directed, was_capped;
} NoteDotStats;

typedef struct {
    char     id[DOT_ID_CAP];
    char     label[DOT_LABEL_CAP];
    DotShape shape;
    Color    fill, border, fontcolor;
    b32      has_fill, has_border, has_fontcolor;
    u8       rank, order;
    f32      bary, w, h, cx, cy;
} DotNode;

typedef struct {
    DotNodeH src, dst;
    u8       flags;
    char     label[DOT_EDGE_LBL_CAP];
    Color    col;
} DotEdge;
BASE_STATIC_ASSERT(sizeof(DotEdge) <= 56, "DotEdge compact");

typedef struct {
    DotShape shape;
    Color    fill, border, fontcolor;
    b32      has_fill, has_border, has_fontcolor;
} DotAttrStyle;

typedef struct {
    DotNode     *nodes;
    i32          node_count, edge_count;
    DotEdge     *edges;
    DotRankDir   rankdir;
    b32          is_directed, was_capped, has_def_edge_col;
    DotAttrStyle def_node;
    Color        def_edge_col;
} DotGraph;

typedef u8 DotTokKind;
enum {
    DTOK_EOF = 0, DTOK_ID = 1, DTOK_ARROW = 2, DTOK_DASH = 3, DTOK_LBRACE = 4, DTOK_RBRACE = 5,
    DTOK_LBRACK = 6, DTOK_RBRACK = 7, DTOK_EQ = 8, DTOK_SEMI = 9, DTOK_COMMA = 10, DTOK_COLON = 11,
};

typedef struct {
    const u8 *src;
    isize     len, pos;
} DotLexer;

typedef struct {
    DotTokKind kind;
    char       text[DOT_TOK_CAP];
    isize      len;
} DotTok;

/* ---- Lexer ---- */

static void dot_skip_ws_comments(DotLexer *lx) {
    while (lx->pos < lx->len) {
        u8 c = lx->src[lx->pos];
        if (ascii_is_space(c)) {
            lx->pos++;
            continue;
        }
        if ((c == '/' && lx->pos + 1 < lx->len && lx->src[lx->pos + 1] == '/') || c == '#') {
            while (lx->pos < lx->len && lx->src[lx->pos] != '\n') lx->pos++;
            continue;
        }
        if (c == '/' && lx->pos + 1 < lx->len && lx->src[lx->pos + 1] == '*') {
            lx->pos += 2;
            while (lx->pos + 1 < lx->len &&
                   !(lx->src[lx->pos] == '*' && lx->src[lx->pos + 1] == '/')) lx->pos++;
            lx->pos = (lx->pos + 1 < lx->len) ? (lx->pos + 2) : lx->len;
            continue;
        }
        break;
    }
}

static b32 dot_is_ident_char(u8 c) {
    return ascii_is_alnum(c) || c == '_' || c == '.' || c >= (u8)UTF8_ASCII_LIMIT;
}

static b32 dot_next_tok(DotLexer *lx, DotTok *out) {
    static const u8 kPunctCh[] = { '{', '}', '[', ']', '=', ';', ',', ':' };
    static const DotTokKind kPunctKind[] = {
        DTOK_LBRACE, DTOK_RBRACE, DTOK_LBRACK, DTOK_RBRACK,
        DTOK_EQ, DTOK_SEMI, DTOK_COMMA, DTOK_COLON,
    };
    out->kind = DTOK_EOF;
    out->len = 0;
    out->text[0] = 0;
    for (;;) {
        dot_skip_ws_comments(lx);
        if (lx->pos >= lx->len) return 0;
        u8 c = lx->src[lx->pos];
        for (isize i = 0; i < countof(kPunctCh); ++i) {
            if (c == kPunctCh[i]) {
                lx->pos++;
                out->kind = kPunctKind[i];
                return 1;
            }
        }
        if (c == '-' && lx->pos + 1 < lx->len && (lx->src[lx->pos + 1] == '>' || lx->src[lx->pos + 1] == '-')) {
            out->kind = (lx->src[lx->pos + 1] == '>') ? DTOK_ARROW : DTOK_DASH;
            lx->pos += 2;
            return 1;
        }
        if (c == '"') {
            lx->pos++;
            isize w = 0;
            while (lx->pos < lx->len && lx->src[lx->pos] != '"') {
                u8 ch = lx->src[lx->pos++];
                if (ch == '\\' && lx->pos < lx->len) {
                    u8 nx = lx->src[lx->pos++];
                    ch = (nx == 'n' || nx == 'l' || nx == 'r' || nx == 't') ? (u8)' ' : nx;
                }
                if (w + 1 < DOT_TOK_CAP) out->text[w++] = (char)ch;
            }
            if (lx->pos < lx->len && lx->src[lx->pos] == '"') lx->pos++;
            out->text[w] = 0;
            out->len = w;
            out->kind = DTOK_ID;
            return 1;
        }
        if (c == '<') {
            i32 depth = 1;
            lx->pos++;
            isize w = 0;
            b32 in_tag = 0;
            while (lx->pos < lx->len && depth > 0) {
                u8 ch = lx->src[lx->pos++];
                if (ch == '<') {
                    depth++;
                    in_tag = 1;
                } else if (ch == '>') {
                    depth--;
                    in_tag = 0;
                } else if (!in_tag && w + 1 < DOT_TOK_CAP) {
                    out->text[w++] = ascii_is_space(ch) ? ' ' : (char)ch;
                }
            }
            out->text[w] = 0;
            out->len = w;
            out->kind = DTOK_ID;
            return 1;
        }
        isize w = 0;
        if (c == '-' && lx->pos + 1 < lx->len && ascii_is_digit(lx->src[lx->pos + 1])) {
            out->text[w++] = '-';
            lx->pos++;
        }
        while (lx->pos < lx->len && dot_is_ident_char(lx->src[lx->pos])) {
            if (w + 1 < DOT_TOK_CAP) out->text[w++] = (char)lx->src[lx->pos];
            lx->pos++;
        }
        if (w == 0) {
            lx->pos++;
            continue;
        }
        out->text[w] = 0;
        out->len = w;
        out->kind = DTOK_ID;
        return 1;
    }
}

/* ---- Graph Construction & Parsing ---- */

static DotNodeH dot_find_or_add_node(DotGraph *g, Str id) {
    if (id.len <= 0) return dot_node_h_nil();
    char clean[DOT_ID_CAP];
    cstr_copy(clean, DOT_ID_CAP, id);
    for (i32 i = 1; i <= g->node_count; ++i) {
        if (cstr_eq(g->nodes[i].id, clean)) return dot_node_h_make((u8)i);
    }
    if (g->node_count >= DOT_MAX_NODES) {
        g->was_capped = 1;
        return dot_node_h_nil();
    }
    DotNodeH h = dot_node_h_make((u8)(++g->node_count));
    DotNode *nd = &g->nodes[h.v];
    mem_zero(nd, sizeof(*nd));
    cstr_copy_cstr(nd->id, DOT_ID_CAP, clean);
    cstr_copy_cstr(nd->label, DOT_LABEL_CAP, clean);
    nd->shape = (g->def_node.shape != DOT_SHAPE_NONE) ? g->def_node.shape : DOT_SHAPE_ELLIPSE;
    nd->has_fill = g->def_node.has_fill;
    nd->fill = g->def_node.fill;
    nd->has_border = g->def_node.has_border;
    nd->border = g->def_node.border;
    nd->has_fontcolor = g->def_node.has_fontcolor;
    nd->fontcolor = g->def_node.fontcolor;
    return h;
}

static i32 dot_add_edge(DotGraph *g, DotNodeH src, DotNodeH dst, b32 directed) {
    if (dot_node_h_is_nil(src) || dot_node_h_is_nil(dst)) return IDX_NONE;
    if (g->edge_count >= DOT_MAX_EDGES) {
        g->was_capped = 1;
        return IDX_NONE;
    }
    i32 idx = g->edge_count++;
    DotEdge *e = &g->edges[idx];
    mem_zero(e, sizeof(*e));
    e->src = src;
    e->dst = dst;
    e->flags = (u8)((directed ? DOT_EDGE_F_DIRECTED : 0u) |
                    (g->has_def_edge_col ? DOT_EDGE_F_HAS_COL : 0u));
    e->col = g->def_edge_col;
    return idx;
}

static DotShape dot_parse_shape(Str val) {
    if (str_eq_nocase(val, STR("box")) || str_eq_nocase(val, STR("rect")) ||
        str_eq_nocase(val, STR("rectangle")) || str_eq_nocase(val, STR("square")) ||
        str_eq_nocase(val, STR("record")) || str_eq_nocase(val, STR("Mrecord"))) {
        return DOT_SHAPE_BOX;
    }
    if (str_eq_nocase(val, STR("circle")) || str_eq_nocase(val, STR("doublecircle"))) return DOT_SHAPE_CIRCLE;
    if (str_eq_nocase(val, STR("diamond")) || str_eq_nocase(val, STR("Mdiamond"))) return DOT_SHAPE_DIAMOND;
    if (str_eq_nocase(val, STR("plaintext")) || str_eq_nocase(val, STR("plain")) ||
        str_eq_nocase(val, STR("none"))) {
        return DOT_SHAPE_PLAINTEXT;
    }
    return DOT_SHAPE_ELLIPSE;
}

static void dot_apply_rankdir(DotGraph *g, Str val) {
    if (str_eq_nocase(val, STR("LR"))) g->rankdir = DOT_DIR_LR;
    else if (str_eq_nocase(val, STR("RL"))) g->rankdir = DOT_DIR_RL;
    else if (str_eq_nocase(val, STR("BT"))) g->rankdir = DOT_DIR_BT;
    else if (str_eq_nocase(val, STR("TB")) || str_eq_nocase(val, STR("TD"))) g->rankdir = DOT_DIR_TB;
}

static void dot_set_color_slot(Color col, Color *n_dst, b32 *n_has, Color *s_dst, b32 *s_has) {
    if (n_dst && n_has) {
        *n_dst = col;
        *n_has = 1;
    }
    if (s_dst && s_has) {
        *s_dst = col;
        *s_has = 1;
    }
}

static void dot_parse_attr_list(DotLexer *lx, DotGraph *g, DotAttrStyle *opt_st,
                                DotNode *opt_nd, DotEdge *opt_edges, i32 edge_cnt) {
    DotTok k;
    DotTok eq;
    DotTok v;
    while (dot_next_tok(lx, &k)) {
        if (k.kind == DTOK_RBRACK || k.kind == DTOK_EOF) break;
        if (k.kind != DTOK_ID) continue;
        DotLexer saved = *lx;
        if (!dot_next_tok(lx, &eq) || eq.kind != DTOK_EQ) {
            *lx = saved;
            continue;
        }
        if (!dot_next_tok(lx, &v) || v.kind != DTOK_ID) continue;
        Str ks = str_make(k.text, k.len);
        Str vs = str_make(v.text, v.len);
        Color col = rgba(0, 0, 0, RGBA_MAX);
        b32 is_none = 0;

        if (str_eq_nocase(ks, STR("rankdir"))) dot_apply_rankdir(g, vs);
        else if (str_eq_nocase(ks, STR("label"))) {
            if (opt_nd) cstr_copy(opt_nd->label, DOT_LABEL_CAP, vs);
            for (i32 i = 0; i < edge_cnt; ++i) cstr_copy(opt_edges[i].label, DOT_EDGE_LBL_CAP, vs);
        } else if (str_eq_nocase(ks, STR("shape"))) {
            DotShape sh = dot_parse_shape(vs);
            if (opt_nd) opt_nd->shape = sh;
            if (opt_st) opt_st->shape = sh;
        } else if (vis_parse_css_color(vs, &col, &is_none) && !is_none) {
            if (str_eq_nocase(ks, STR("fillcolor"))) {
                dot_set_color_slot(col, opt_nd ? &opt_nd->fill : 0, opt_nd ? &opt_nd->has_fill : 0,
                                   opt_st ? &opt_st->fill : 0, opt_st ? &opt_st->has_fill : 0);
            } else if (str_eq_nocase(ks, STR("color"))) {
                dot_set_color_slot(col, opt_nd ? &opt_nd->border : 0, opt_nd ? &opt_nd->has_border : 0,
                                   opt_st ? &opt_st->border : 0, opt_st ? &opt_st->has_border : 0);
                for (i32 i = 0; i < edge_cnt; ++i) {
                    opt_edges[i].col = col;
                    opt_edges[i].flags |= DOT_EDGE_F_HAS_COL;
                }
            } else if (str_eq_nocase(ks, STR("fontcolor"))) {
                dot_set_color_slot(col, opt_nd ? &opt_nd->fontcolor : 0, opt_nd ? &opt_nd->has_fontcolor : 0,
                                   opt_st ? &opt_st->fontcolor : 0, opt_st ? &opt_st->has_fontcolor : 0);
            }
        }
    }
}

static void dot_skip_port(DotLexer *lx) {
    for (i32 i = 0; i < 2; ++i) {
        DotLexer saved = *lx;
        DotTok t;
        if (dot_next_tok(lx, &t) && t.kind == DTOK_COLON) {
            DotTok p;
            (void)dot_next_tok(lx, &p);
        } else {
            *lx = saved;
            break;
        }
    }
}

static void dot_parse_document(DotGraph *g, Str src) {
    isize use_len = src.len;
    if (use_len > DOT_MAX_INPUT) {
        use_len = DOT_MAX_INPUT;
        g->was_capped = 1;
    }
    DotLexer lx = { src.data, use_len, 0 };
    DotTok tok;

    while (dot_next_tok(&lx, &tok)) {
        if (tok.kind != DTOK_ID) continue;
        Str ts = str_make(tok.text, tok.len);
        if (str_eq_nocase(ts, STR("strict"))) continue;
        if (str_eq_nocase(ts, STR("digraph")) || str_eq_nocase(ts, STR("graph")) ||
            str_eq_nocase(ts, STR("subgraph"))) {
            if (str_eq_nocase(ts, STR("digraph"))) g->is_directed = 1;
            DotLexer saved = lx;
            DotTok nx;
            if (dot_next_tok(&lx, &nx)) {
                if (nx.kind == DTOK_LBRACK) dot_parse_attr_list(&lx, g, 0, 0, 0, 0);
                else if (nx.kind == DTOK_ID) {
                    DotLexer s2 = lx;
                    DotTok n2;
                    if (!dot_next_tok(&lx, &n2) || n2.kind != DTOK_LBRACE) lx = s2;
                } else if (nx.kind != DTOK_LBRACE) lx = saved;
            }
            continue;
        }
        if (str_eq_nocase(ts, STR("node")) || str_eq_nocase(ts, STR("edge"))) {
            DotLexer saved = lx;
            DotTok nx;
            if (dot_next_tok(&lx, &nx) && nx.kind == DTOK_LBRACK) {
                if (ascii_lower(ts.data[0]) == 'n') dot_parse_attr_list(&lx, g, &g->def_node, 0, 0, 0);
                else {
                    DotAttrStyle est = {0};
                    dot_parse_attr_list(&lx, g, &est, 0, 0, 0);
                    if (est.has_border) {
                        g->def_edge_col = est.border;
                        g->has_def_edge_col = 1;
                    }
                }
                continue;
            }
            lx = saved;
        }

        dot_skip_port(&lx);
        DotLexer saved = lx;
        DotTok nx;
        if (!dot_next_tok(&lx, &nx)) {
            (void)dot_find_or_add_node(g, ts);
            break;
        }
        if (nx.kind == DTOK_EQ) {
            DotTok val;
            if (dot_next_tok(&lx, &val) && val.kind == DTOK_ID && str_eq_nocase(ts, STR("rankdir"))) {
                dot_apply_rankdir(g, str_make(val.text, val.len));
            }
            continue;
        }

        DotNodeH first = dot_find_or_add_node(g, ts);
        if (nx.kind == DTOK_ARROW || nx.kind == DTOK_DASH) {
            i32 e_start = g->edge_count;
            DotNodeH prev = first;
            for (;;) {
                b32 dir = (nx.kind == DTOK_ARROW) ? 1 : g->is_directed;
                if (nx.kind == DTOK_ARROW) g->is_directed = 1;
                DotTok rhs;
                if (!dot_next_tok(&lx, &rhs)) break;
                if (rhs.kind == DTOK_LBRACE) {
                    DotTok item;
                    while (dot_next_tok(&lx, &item) && item.kind != DTOK_RBRACE) {
                        if (item.kind == DTOK_ID) {
                            dot_skip_port(&lx);
                            DotNodeH dst = dot_find_or_add_node(g, str_make(item.text, item.len));
                            (void)dot_add_edge(g, prev, dst, dir);
                        }
                    }
                    break;
                }
                if (rhs.kind != DTOK_ID) break;
                dot_skip_port(&lx);
                DotNodeH cur = dot_find_or_add_node(g, str_make(rhs.text, rhs.len));
                (void)dot_add_edge(g, prev, cur, dir);
                prev = cur;
                DotLexer s2 = lx;
                if (!dot_next_tok(&lx, &nx) || (nx.kind != DTOK_ARROW && nx.kind != DTOK_DASH)) {
                    lx = s2;
                    break;
                }
            }
            DotLexer s3 = lx;
            DotTok ab;
            if (dot_next_tok(&lx, &ab) && ab.kind == DTOK_LBRACK) {
                i32 ec = g->edge_count - e_start;
                dot_parse_attr_list(&lx, g, 0, 0, ec > 0 ? &g->edges[e_start] : 0, ec);
            } else lx = s3;
        } else if (nx.kind == DTOK_LBRACK) {
            dot_parse_attr_list(&lx, g, 0, dot_node_h_is_valid(first) ? &g->nodes[first.v] : 0, 0, 0);
        } else {
            lx = saved;
        }
    }
}

/* ---- Deterministic Cycle-Safe Sugiyama Layered Layout ---- */

static void dot_bary_sort_rank(DotGraph *g, DotNodeH *list, i32 cnt, i32 r, b32 forward) {
    for (i32 i = 0; i < cnt; ++i) {
        DotNodeH u = list[i];
        f32 sum = 0.0f;
        i32 deg = 0;
        for (i32 e = 0; e < g->edge_count; ++e) {
            DotNodeH nb = dot_node_h_nil();
            if (forward && dot_node_h_eq(g->edges[e].dst, u) && (i32)g->nodes[g->edges[e].src.v].rank < r) {
                nb = g->edges[e].src;
            } else if (!forward && dot_node_h_eq(g->edges[e].src, u) && (i32)g->nodes[g->edges[e].dst.v].rank > r) {
                nb = g->edges[e].dst;
            }
            if (dot_node_h_is_valid(nb)) {
                sum += (f32)g->nodes[nb.v].order;
                deg++;
            }
        }
        g->nodes[u.v].bary = (deg > 0) ? (sum / (f32)deg) : (f32)g->nodes[u.v].order;
    }
    for (i32 i = 1; i < cnt; ++i) {
        DotNodeH key = list[i];
        i32 j = i - 1;
        while (j >= 0 && (g->nodes[list[j].v].bary > g->nodes[key.v].bary ||
                          (g->nodes[list[j].v].bary == g->nodes[key.v].bary && list[j].v > key.v))) {
            list[j + 1] = list[j];
            j--;
        }
        list[j + 1] = key;
    }
    for (i32 i = 0; i < cnt; ++i) g->nodes[list[i].v].order = (u8)i;
}

static i32 dot_layout_graph(DotGraph *g, Arena *scratch) {
    i32 n = g->node_count;
    if (n <= 0) return 0;

    i32 *indeg = arena_push(scratch, i32, n + 1);
    DotNodeH *topo = arena_push(scratch, DotNodeH, n);
    i32 *topo_pos = arena_push(scratch, i32, n + 1);
    b32 *done = arena_push(scratch, b32, n + 1);
    for (i32 i = 0; i < g->edge_count; ++i) {
        if (!dot_node_h_eq(g->edges[i].src, g->edges[i].dst)) indeg[g->edges[i].dst.v]++;
    }

    i32 tcnt = 0;
    while (tcnt < n) {
        DotNodeH pick = dot_node_h_nil();
        for (i32 i = 1; i <= n; ++i) {
            if (!done[i] && indeg[i] <= 0) {
                pick = dot_node_h_make((u8)i);
                break;
            }
        }
        if (dot_node_h_is_nil(pick)) {
            for (i32 i = 1; i <= n; ++i) {
                if (!done[i]) {
                    pick = dot_node_h_make((u8)i);
                    break;
                }
            }
        }
        done[pick.v] = 1;
        topo_pos[pick.v] = tcnt;
        topo[tcnt++] = pick;
        for (i32 e = 0; e < g->edge_count; ++e) {
            if (dot_node_h_eq(g->edges[e].src, pick) && !dot_node_h_eq(g->edges[e].dst, pick)) {
                indeg[g->edges[e].dst.v]--;
            }
        }
    }

    i32 max_rank = 0;
    for (i32 ti = 0; ti < n; ++ti) {
        DotNodeH u = topo[ti];
        for (i32 e = 0; e < g->edge_count; ++e) {
            if (dot_node_h_eq(g->edges[e].src, u) && topo_pos[g->edges[e].dst.v] > topo_pos[u.v]) {
                DotNodeH v = g->edges[e].dst;
                i32 nr = (i32)g->nodes[u.v].rank + 1;
                if ((i32)g->nodes[v.v].rank < nr) {
                    g->nodes[v.v].rank = (u8)nr;
                    if (nr > max_rank) max_rank = nr;
                }
            }
        }
    }

    i32 rank_count = max_rank + 1;
    i32 *rcount = arena_push(scratch, i32, rank_count);
    DotNodeH *rlists = arena_push(scratch, DotNodeH, rank_count * n);
    for (i32 i = 1; i <= n; ++i) {
        i32 r = (i32)g->nodes[i].rank;
        g->nodes[i].order = (u8)rcount[r];
        rlists[r * n + rcount[r]++] = dot_node_h_make((u8)i);
    }

    for (i32 pass = 0; pass < DOT_BARY_PASSES; ++pass) {
        for (i32 r = 1; r < rank_count; ++r) dot_bary_sort_rank(g, rlists + r * n, rcount[r], r, 1);
        for (i32 r = rank_count - 2; r >= 0; --r) dot_bary_sort_rank(g, rlists + r * n, rcount[r], r, 0);
    }

    for (i32 i = 1; i <= n; ++i) {
        DotNode *nd = &g->nodes[i];
        i32 tw = os_text_width(OS_FONT_REGULAR, DOT_NODE_FONT_PX, str_from_cstr(nd->label));
        if (nd->shape == DOT_SHAPE_BOX) {
            nd->w = (f32)i32_clamp(DOT_NODE_MIN_W, tw + DOT_NODE_PAD_X, DOT_NODE_MAX_W);
            nd->h = (f32)DOT_NODE_MIN_H;
        } else if (nd->shape == DOT_SHAPE_CIRCLE) {
            f32 d = (f32)i32_clamp(DOT_CIRCLE_MIN_D, tw + DOT_NODE_PAD_X, DOT_NODE_MAX_W);
            nd->w = d;
            nd->h = d;
        } else if (nd->shape == DOT_SHAPE_DIAMOND) {
            nd->w = (f32)i32_clamp(DOT_DIAMOND_MIN_W, tw + DOT_DIAMOND_PAD_X, DOT_NODE_MAX_W);
            nd->h = f32_max((f32)DOT_DIAMOND_MIN_H, nd->w * DOT_DIAMOND_RATIO);
        } else if (nd->shape == DOT_SHAPE_PLAINTEXT) {
            nd->w = (f32)i32_clamp(DOT_PLAIN_MIN_W, tw + DOT_PLAIN_PAD_X, DOT_NODE_MAX_W);
            nd->h = (f32)DOT_PLAIN_MIN_H;
        } else {
            nd->w = (f32)i32_clamp(DOT_ELLIPSE_MIN_W, tw + DOT_ELLIPSE_PAD_X, DOT_NODE_MAX_W);
            nd->h = (f32)DOT_ELLIPSE_MIN_H;
        }
    }

    b32 horiz = (g->rankdir == DOT_DIR_LR || g->rankdir == DOT_DIR_RL);
    b32 rev = (g->rankdir == DOT_DIR_BT || g->rankdir == DOT_DIR_RL);
    f32 primary = 0.0f;
    for (i32 ri = 0; ri < rank_count; ++ri) {
        i32 r = rev ? (rank_count - 1 - ri) : ri;
        i32 cnt = rcount[r];
        DotNodeH *list = rlists + r * n;
        f32 max_p = 0.0f;
        f32 span = 0.0f;
        for (i32 i = 0; i < cnt; ++i) {
            DotNode *nd = &g->nodes[list[i].v];
            max_p = f32_max(max_p, horiz ? nd->w : nd->h);
            span += (horiz ? nd->h : nd->w) + ((i > 0) ? (f32)DOT_NODE_GAP : 0.0f);
        }
        f32 sec = -span * VIS_ROUND_HALF;
        for (i32 i = 0; i < cnt; ++i) {
            DotNode *nd = &g->nodes[list[i].v];
            nd->cx = horiz ? (primary + max_p * VIS_ROUND_HALF) : (sec + nd->w * VIS_ROUND_HALF);
            nd->cy = horiz ? (sec + nd->h * VIS_ROUND_HALF) : (primary + max_p * VIS_ROUND_HALF);
            sec += (horiz ? nd->h : nd->w) + (f32)DOT_NODE_GAP;
        }
        primary += max_p + (f32)DOT_RANK_GAP;
    }
    return rank_count;
}

/* ---- Rendering ---- */

static void dot_node_anchor(const DotNode *nd, f32 tx, f32 ty, f32 *ox, f32 *oy) {
    f32 dx = tx - nd->cx;
    f32 dy = ty - nd->cy;
    f32 hw = nd->w * VIS_ROUND_HALF;
    f32 hh = nd->h * VIS_ROUND_HALF;
    if (f32_abs(dx) < VIS_EPS && f32_abs(dy) < VIS_EPS) {
        *ox = nd->cx;
        *oy = nd->cy;
        return;
    }
    f32 t = 1.0f;
    if (nd->shape == DOT_SHAPE_ELLIPSE || nd->shape == DOT_SHAPE_CIRCLE) {
        f32 k = draw_f32_sqrt((dx * dx) / f32_max(VIS_EPS, hw * hw) + (dy * dy) / f32_max(VIS_EPS, hh * hh));
        t = (k > VIS_EPS) ? (1.0f / k) : 1.0f;
    } else if (nd->shape == DOT_SHAPE_DIAMOND) {
        f32 k = f32_abs(dx) / f32_max(VIS_EPS, hw) + f32_abs(dy) / f32_max(VIS_EPS, hh);
        t = (k > VIS_EPS) ? (1.0f / k) : 1.0f;
    } else {
        f32 kx = (f32_abs(dx) > VIS_EPS) ? (hw / f32_abs(dx)) : DOT_INF_K;
        f32 ky = (f32_abs(dy) > VIS_EPS) ? (hh / f32_abs(dy)) : DOT_INF_K;
        t = f32_min(kx, ky);
    }
    if (t > 1.0f) t = 1.0f;
    *ox = nd->cx + dx * t;
    *oy = nd->cy + dy * t;
}

static void dot_draw_arrow(SwCanvas *c, f32 x0, f32 y0, f32 x1, f32 y1, f32 scale, Color col) {
    f32 dx = x1 - x0;
    f32 dy = y1 - y0;
    f32 len = draw_f32_sqrt(dx * dx + dy * dy);
    if (len < VIS_EPS) return;
    f32 ux = dx / len;
    f32 uy = dy / len;
    f32 al = f32_clamp(DOT_ARROW_LEN_MIN, DOT_ARROW_LEN * scale, DOT_ARROW_LEN_MAX);
    f32 aw = f32_clamp(DOT_ARROW_W_MIN, DOT_ARROW_HALF_W * scale, DOT_ARROW_W_MAX);
    f32 bx = x1 - ux * al;
    f32 by = y1 - uy * al;
    draw_tri_aa(c, x1, y1, bx - uy * aw, by + ux * aw, bx + uy * aw, by - ux * aw, col);
}

static void dot_draw_node_shape(SwCanvas *c, const DotNode *nd, f32 scale, f32 ox, f32 oy,
                                Color fill, Color bdr, f32 *xs_buf, SvgSeg *seg_buf) {
    if (nd->shape == DOT_SHAPE_PLAINTEXT) return;
    f32 cx = nd->cx * scale + ox;
    f32 cy = nd->cy * scale + oy;
    f32 hw = nd->w * VIS_ROUND_HALF * scale;
    f32 hh = nd->h * VIS_ROUND_HALF * scale;
    SvgMat id = svg_mat_ident();
    i32 nseg = 0;

    if (nd->shape == DOT_SHAPE_ELLIPSE || nd->shape == DOT_SHAPE_CIRCLE) {
        vis_emit_ellipse_segs(seg_buf, &nseg, DOT_SEG_BUF_CAP, 0, id, cx, cy, hw, hh, DOT_ELLIPSE_SEGS);
    } else if (nd->shape == DOT_SHAPE_DIAMOND) {
        f32 px[DOT_DIAMOND_VERTS] = { cx, cx + hw, cx, cx - hw };
        f32 py[DOT_DIAMOND_VERTS] = { cy - hh, cy, cy + hh, cy };
        for (i32 i = 0; i < DOT_DIAMOND_VERTS; ++i) {
            i32 j = (i + 1) % DOT_DIAMOND_VERTS;
            vis_push_seg(seg_buf, &nseg, DOT_SEG_BUF_CAP, 0, id, px[i], py[i], px[j], py[j], SVG_SEG_NORMAL);
        }
    } else {
        f32 r = f32_min(DOT_BOX_RADIUS * scale, f32_min(hw, hh) * VIS_ROUND_HALF);
        vis_emit_rrect_segs(seg_buf, &nseg, DOT_SEG_BUF_CAP, 0, id,
                            cx - hw, cy - hh, hw * VIS_TWO, hh * VIS_TWO, r, r, DOT_BOX_CORNER_N);
    }

    vis_fill_segs_evenodd(c, seg_buf, nseg, 1.0f, 0.0f, 0.0f, fill, xs_buf);
    f32 bw = f32_clamp(1.0f, DOT_BORDER_W * scale, DOT_BORDER_MAX);
    for (i32 i = 0; i < nseg; ++i) {
        vis_draw_line_fast(c, seg_buf[i].x0, seg_buf[i].y0, seg_buf[i].x1, seg_buf[i].y1, bw, bdr);
    }
}

static Color dot_contrast_text(Color bg) {
    i32 luma = ((i32)bg.r * DOT_LUMA_R + (i32)bg.g * DOT_LUMA_G + (i32)bg.b * DOT_LUMA_B) >> DOT_LUMA_SHIFT;
    return (luma >= DOT_LUMA_MID) ? rgb_hex(DOT_NODE_TXT_LIGHT) : rgb_hex(DOT_NODE_TXT_DARK);
}

static void note_dot_render_view(Str src, SwCanvas *dst, b32 dark_theme,
                                 f32 zoom, f32 pan_x, f32 pan_y, NoteDotStats *out_stats) {
    if (out_stats) mem_zero(out_stats, sizeof(*out_stats));
    if (!dst || !dst->pixels || dst->w <= 0 || dst->h <= 0) return;
    f32 z = (zoom == zoom && zoom > 0.0f) ? f32_clamp(SVG_ZOOM_MIN, zoom, SVG_ZOOM_MAX) : 1.0f;
    f32 px_off = (pan_x == pan_x) ? pan_x : 0.0f;
    f32 py_off = (pan_y == pan_y) ? pan_y : 0.0f;

    Color bg = rgb_hex(dark_theme ? DOT_BG_DARK : DOT_BG_LIGHT);
    canvas_clear(dst, bg);
    u32 gpx = color_pack_xrgb(rgb_hex(dark_theme ? DOT_GRID_DARK : DOT_GRID_LIGHT));
    for (i32 y = DOT_GRID_STEP / 2; y < dst->h; y += DOT_GRID_STEP) {
        u32 *row = dst->pixels + (usize)y * (usize)dst->w;
        for (i32 x = DOT_GRID_STEP / 2; x < dst->w; x += DOT_GRID_STEP) row[x] = gpx;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    DotGraph *g = arena_new(scratch.arena, DotGraph);
    g->nodes = arena_push(scratch.arena, DotNode, DOT_MAX_NODES + 1);
    g->edges = arena_push(scratch.arena, DotEdge, DOT_MAX_EDGES);
    dot_parse_document(g, src);
    i32 rank_count = dot_layout_graph(g, scratch.arena);

    if (g->node_count > 0) {
        f32 min_x = g->nodes[1].cx - g->nodes[1].w * VIS_ROUND_HALF;
        f32 max_x = g->nodes[1].cx + g->nodes[1].w * VIS_ROUND_HALF;
        f32 min_y = g->nodes[1].cy - g->nodes[1].h * VIS_ROUND_HALF;
        f32 max_y = g->nodes[1].cy + g->nodes[1].h * VIS_ROUND_HALF;
        for (i32 i = 2; i <= g->node_count; ++i) {
            min_x = f32_min(min_x, g->nodes[i].cx - g->nodes[i].w * VIS_ROUND_HALF);
            max_x = f32_max(max_x, g->nodes[i].cx + g->nodes[i].w * VIS_ROUND_HALF);
            min_y = f32_min(min_y, g->nodes[i].cy - g->nodes[i].h * VIS_ROUND_HALF);
            max_y = f32_max(max_y, g->nodes[i].cy + g->nodes[i].h * VIS_ROUND_HALF);
        }
        min_x -= DOT_LOOP_OFF * VIS_ROUND_HALF;
        max_x += DOT_LOOP_OFF * VIS_ROUND_HALF;
        min_y -= DOT_LOOP_OFF * VIS_ROUND_HALF;
        max_y += DOT_LOOP_OFF * VIS_ROUND_HALF;

        f32 bw = f32_max(1.0f, max_x - min_x);
        f32 bh = f32_max(1.0f, max_y - min_y);
        f32 fit_s = f32_min(DOT_MAX_ZOOM, f32_min((f32)i32_max(1, dst->w - DOT_FIT_PAD_PX * 2) / bw,
                                                  (f32)i32_max(1, dst->h - DOT_FIT_PAD_PX * 2) / bh));
        f32 scale = fit_s * z;
        f32 ox = ((f32)dst->w - bw * scale) * VIS_ROUND_HALF - min_x * scale + px_off;
        f32 oy = ((f32)dst->h - bh * scale) * VIS_ROUND_HALF - min_y * scale + py_off;
        Color def_edge = rgb_hex(dark_theme ? DOT_EDGE_DARK : DOT_EDGE_LIGHT);
        f32 ew = f32_clamp(1.0f, DOT_EDGE_W * scale, DOT_EDGE_MAX);
        i32 efpx = i32_clamp(DOT_MIN_FONT_PX, (i32)((f32)DOT_EDGE_FONT_PX * scale + VIS_ROUND_HALF), DOT_NODE_FONT_PX);

        for (i32 i = 0; i < g->edge_count; ++i) {
            const DotEdge *e = &g->edges[i];
            const DotNode *sn = &g->nodes[e->src.v];
            const DotNode *dn = &g->nodes[e->dst.v];
            Color ecol = (e->flags & DOT_EDGE_F_HAS_COL) ? e->col : def_edge;
            f32 sx = 0.0f;
            f32 sy = 0.0f;
            f32 ex = 0.0f;
            f32 ey = 0.0f;
            f32 mx = 0.0f;
            f32 my = 0.0f;

            if (dot_node_h_eq(e->src, e->dst)) {
                sx = (sn->cx + sn->w * VIS_ROUND_HALF) * scale + ox;
                sy = (sn->cy - sn->h * DOT_QUARTER) * scale + oy;
                ex = sx;
                ey = (sn->cy + sn->h * DOT_QUARTER) * scale + oy;
                mx = sx + DOT_LOOP_OFF * scale;
                my = sn->cy * scale + oy;
            } else {
                b32 has_rev = 0;
                for (i32 j = 0; j < g->edge_count; ++j) {
                    if (dot_node_h_eq(g->edges[j].src, e->dst) && dot_node_h_eq(g->edges[j].dst, e->src)) {
                        has_rev = 1;
                        break;
                    }
                }
                dot_node_anchor(sn, dn->cx, dn->cy, &sx, &sy);
                dot_node_anchor(dn, sn->cx, sn->cy, &ex, &ey);
                sx = sx * scale + ox;
                sy = sy * scale + oy;
                ex = ex * scale + ox;
                ey = ey * scale + oy;
                f32 dx = ex - sx;
                f32 dy = ey - sy;
                f32 len = f32_max(1.0f, draw_f32_sqrt(dx * dx + dy * dy));
                f32 bend = has_rev ? (DOT_CURVE_BIDIR_OFF * scale)
                                   : ((i32_abs((i32)dn->rank - (i32)sn->rank) > 1) ? (DOT_CURVE_SKIP_OFF * scale) : 0.0f);
                mx = (sx + ex) * VIS_ROUND_HALF - (dy / len) * bend;
                my = (sy + ey) * VIS_ROUND_HALF + (dx / len) * bend;
            }

            f32 px = sx;
            f32 py = sy;
            f32 prev_x = sx;
            f32 prev_y = sy;
            for (i32 s = 1; s <= DOT_CURVE_SEGS; ++s) {
                f32 t = (f32)s / (f32)DOT_CURVE_SEGS;
                f32 u = 1.0f - t;
                f32 nx = u * u * sx + VIS_TWO * u * t * mx + t * t * ex;
                f32 ny = u * u * sy + VIS_TWO * u * t * my + t * t * ey;
                vis_draw_line_fast(dst, px, py, nx, ny, ew, ecol);
                prev_x = px;
                prev_y = py;
                px = nx;
                py = ny;
            }
            if (e->flags & DOT_EDGE_F_DIRECTED) dot_draw_arrow(dst, prev_x, prev_y, ex, ey, scale, ecol);
            if (e->label[0]) {
                Str el = str_from_cstr(e->label);
                OS_FontMetrics efm = os_font_metrics(OS_FONT_REGULAR, efpx);
                i32 etw = os_text_width(OS_FONT_REGULAR, efpx, el);
                f32 lx = DOT_QUARTER * sx + VIS_ROUND_HALF * mx + DOT_QUARTER * ex;
                f32 ly = DOT_QUARTER * sy + VIS_ROUND_HALF * my + DOT_QUARTER * ey;
                Rect pr = rect_make((i32)lx - etw / 2 - DOT_BOX_CORNER_N, (i32)ly - efm.line_height / 2 - 1,
                                    etw + DOT_BOX_CORNER_N * 2, efm.line_height + 2);
                draw_rect_fill(dst, pr, bg);
                draw_text(dst, OS_FONT_REGULAR, efpx, pr.x + DOT_BOX_CORNER_N, pr.y + 1, el, ecol);
            }
        }

        f32 *xs_buf = arena_push_raw(scratch.arena, f32, SVG_SCAN_X_CAP);
        SvgSeg *seg_buf = arena_push_raw(scratch.arena, SvgSeg, DOT_SEG_BUF_CAP);
        Color def_fill = rgb_hex(dark_theme ? DOT_NODE_FILL_DARK : DOT_NODE_FILL_LIGHT);
        Color def_bdr = rgb_hex(dark_theme ? DOT_NODE_BDR_DARK : DOT_NODE_BDR_LIGHT);
        i32 nfpx = i32_clamp(DOT_MIN_FONT_PX, (i32)((f32)DOT_NODE_FONT_PX * scale + VIS_ROUND_HALF), DOT_MAX_FONT_PX);
        OS_FontMetrics nfm = os_font_metrics(OS_FONT_REGULAR, nfpx);
        char *ebuf = arena_push_raw(scratch.arena, char, DOT_LABEL_CAP);

        for (i32 i = 1; i <= g->node_count; ++i) {
            const DotNode *nd = &g->nodes[i];
            Color nfill = nd->has_fill ? nd->fill : def_fill;
            Color nbdr = nd->has_border ? nd->border : def_bdr;
            Color ntxt = nd->has_fontcolor
                             ? nd->fontcolor
                             : (nd->shape == DOT_SHAPE_PLAINTEXT
                                    ? rgb_hex(dark_theme ? DOT_NODE_TXT_DARK : DOT_NODE_TXT_LIGHT)
                                    : dot_contrast_text(nfill));
            dot_draw_node_shape(dst, nd, scale, ox, oy, nfill, nbdr, xs_buf, seg_buf);
            i32 max_tw = i32_max(DOT_MIN_FONT_PX, (i32)(nd->w * scale) - DOT_MIN_FONT_PX);
            Str fit = ui_ellipsize_text(str_from_cstr(nd->label), OS_FONT_REGULAR, nfpx,
                                        max_tw, ebuf, DOT_LABEL_CAP);
            if (fit.len > 0) {
                i32 tw = os_text_width(OS_FONT_REGULAR, nfpx, fit);
                i32 tx = (i32)(nd->cx * scale + ox + VIS_ROUND_HALF) - tw / 2;
                i32 ty = (i32)(nd->cy * scale + oy + VIS_ROUND_HALF) - nfm.line_height / 2;
                draw_text(dst, OS_FONT_REGULAR, nfpx, tx, ty, fit, ntxt);
            }
        }
    }

    if (out_stats) {
        out_stats->node_count = g->node_count;
        out_stats->edge_count = g->edge_count;
        out_stats->rank_count = rank_count;
        out_stats->is_directed = g->is_directed;
        out_stats->was_capped = g->was_capped;
    }
    scratch_end(scratch);
}

static void note_dot_render(Str src, SwCanvas *dst, b32 dark_theme, NoteDotStats *out_stats) {
    note_dot_render_view(src, dst, dark_theme, 1.0f, 0.0f, 0.0f, out_stats);
}
