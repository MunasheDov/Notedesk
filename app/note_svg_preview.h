#pragma once

/*
 * app/note_svg_preview.h — Pure-C11 Bounded SVG Document Parser & Cached Vector Renderer.
 *
 * Parses <svg>, <g>, <defs>, <symbol>, <use>, <style>, <linearGradient>, <radialGradient>,
 * <stop>, <rect>, <circle>, <ellipse>, <line>, <polyline>, <polygon>, <path> (with W3C F.6.5
 * elliptical arcs + compact flags), and <text>. Supports CSS rules (.class, tag, #id),
 * affine transforms (including skewX/skewY), CSS length units, currentColor, display/visibility,
 * nonzero/evenodd 4x-AA scanline fills, hairline AA strokes, cached NoteSvgDoc, pan/zoom/fit,
 * and background modes. Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_svg_parse.h"

/* ---- Pass 1: Definitions Scanner (<style>, Gradients, id="..." XML Slices) ---- */

static isize svg_find_tag_gt(const u8 *src, isize len, isize start_pos) {
    u8 q = 0u;
    for (isize i = start_pos; i < len; ++i) {
        u8 c = src[i];
        if (q) {
            if (c == q) q = 0u;
        } else if (c == '"' || c == '\'') {
            q = c;
        } else if (c == '>') {
            return i + 1;
        }
    }
    return len;
}

static void svg_apply_stop_attr(Str name, Str val, f32 *io_off, Color *io_col, f32 *io_op) {
    val = svg_strip_important(val);
    if (str_eq_nocase(name, STR("offset"))) {
        *io_off = f32_clamp(0.0f, svg_parse_len(val, *io_off), 1.0f);
    } else if (str_eq_nocase(name, STR("stop-color"))) {
        b32 is_none = 0;
        Color c = *io_col;
        if (vis_parse_css_color(val, &c, &is_none)) *io_col = is_none ? rgba(0, 0, 0, 0) : c;
    } else if (str_eq_nocase(name, STR("stop-opacity"))) {
        *io_op = f32_clamp(0.0f, svg_parse_len(val, *io_op), 1.0f);
    }
}

static void svg_add_grad_stop(SvgGradient *g, f32 off, Color col, f32 op) {
    if (!g || g->stop_count >= SVG_MAX_GRAD_STOPS) return;
    col.a = (u8)((f32)col.a * f32_clamp(0.0f, op, 1.0f) + VIS_ROUND_HALF);
    i32 j = g->stop_count++;
    while (j > 0 && g->stops[j - 1].offset > off) {
        g->stops[j] = g->stops[j - 1];
        j--;
    }
    g->stops[j].offset = off;
    g->stops[j].col = col;
}

static void svg_parse_defs_pass(SvgParser *p, Str src) {
    XmlReader xr;
    xml_reader_init(&xr, src.data, src.len);
    XmlTok tok;
    b32 has_pending = 0;
    SvgDefH def_stack[SVG_DEF_STACK_CAP] = {0};
    i32 xml_depth = 0;
    i32 in_style = 0;
    SvgGradH cur_grad = svg_grad_h_nil();

    while (has_pending || xml_next(&xr, &tok)) {
        has_pending = 0;
        if (tok.kind == XML_EOF || tok.kind == XML_ERR) break;
        if (tok.kind == XML_CLOSE_TAG) {
            if (str_eq_nocase(tok.name, STR("style")) && in_style > 0) in_style--;
            if (str_eq_nocase(tok.name, STR("linearGradient")) ||
                str_eq_nocase(tok.name, STR("radialGradient"))) {
                cur_grad = svg_grad_h_nil();
            }
            if (xml_depth > 0) {
                xml_depth--;
                if (xml_depth < SVG_DEF_STACK_CAP && svg_def_h_is_valid(def_stack[xml_depth])) {
                    p->defs[def_stack[xml_depth].v].end_off = xr.pos;
                    def_stack[xml_depth] = svg_def_h_nil();
                }
            }
            continue;
        }
        if (tok.kind == XML_TEXT || tok.kind == XML_CDATA) {
            if (in_style > 0) svg_parse_css_rules(p, tok.value);
            continue;
        }
        if (tok.kind != XML_OPEN_TAG && tok.kind != XML_SELF_CLOSE_TAG) continue;

        b32 is_open = (tok.kind == XML_OPEN_TAG);
        Str tag = tok.name;
        isize tag_start = (tok.ns.len > 0) ? (isize)(tok.ns.data - xr.src - 1) : (isize)(tok.name.data - xr.src - 1);
        b32 is_svg = str_eq_nocase(tag, STR("svg"));
        b32 is_lg = str_eq_nocase(tag, STR("linearGradient"));
        b32 is_rg = str_eq_nocase(tag, STR("radialGradient"));
        b32 is_stop = str_eq_nocase(tag, STR("stop"));
        b32 is_style = str_eq_nocase(tag, STR("style"));

        Str attr_id = STR_EMPTY;
        Str attr_href = STR_EMPTY;
        Str attr_style = STR_EMPTY;
        Str g_x1 = STR_EMPTY;
        Str g_y1 = STR_EMPTY;
        Str g_x2 = STR_EMPTY;
        Str g_y2 = STR_EMPTY;
        Str g_cx = STR_EMPTY;
        Str g_cy = STR_EMPTY;
        Str g_r = STR_EMPTY;
        u8 g_units = SVG_GRAD_OBJ_BBOX;
        f32 s_off = 0.0f;
        f32 s_op = 1.0f;
        Color s_col = rgba(0, 0, 0, RGBA_MAX);

        while (xml_next(&xr, &tok)) {
            if (tok.kind != XML_ATTR) {
                has_pending = 1;
                break;
            }
            if (str_eq_nocase(tok.name, STR("id"))) attr_id = str_trim(tok.value);
            else if (str_eq_nocase(tok.name, STR("href"))) attr_href = str_trim(tok.value);
            else if (str_eq_nocase(tok.name, STR("style"))) attr_style = tok.value;
            else if (is_svg) {
                if (str_eq_nocase(tok.name, STR("viewBox"))) {
                    f32 vb[SVG_RGB_ARGS_MAX];
                    isize vp = 0;
                    if (svg_read_nums(tok.value, &vp, vb, SVG_RGB_ARGS_MAX) &&
                        vb[2] > 0.0f && vb[SVG_HEX_SHORT_RGB] > 0.0f) {
                        p->has_viewbox = 1;
                        p->vb_x = vb[0];
                        p->vb_y = vb[1];
                        p->vb_w = vb[2];
                        p->vb_h = vb[SVG_HEX_SHORT_RGB];
                    }
                } else if (str_eq_nocase(tok.name, STR("width"))) {
                    b32 pct = 0;
                    f32 w = svg_parse_len_ex(tok.value, 0.0f, 0.0f, &pct);
                    if (!pct && w > 0.0f) {
                        p->doc_w = w;
                        p->has_doc_w = 1;
                    }
                } else if (str_eq_nocase(tok.name, STR("height"))) {
                    b32 pct = 0;
                    f32 h = svg_parse_len_ex(tok.value, 0.0f, 0.0f, &pct);
                    if (!pct && h > 0.0f) {
                        p->doc_h = h;
                        p->has_doc_h = 1;
                    }
                }
            } else if (is_lg || is_rg) {
                if (str_eq_nocase(tok.name, STR("gradientUnits")) &&
                    str_eq_nocase(str_trim(tok.value), STR("userSpaceOnUse"))) {
                    g_units = SVG_GRAD_USER_SPACE;
                } else if (str_eq_nocase(tok.name, STR("x1"))) g_x1 = tok.value;
                else if (str_eq_nocase(tok.name, STR("y1"))) g_y1 = tok.value;
                else if (str_eq_nocase(tok.name, STR("x2"))) g_x2 = tok.value;
                else if (str_eq_nocase(tok.name, STR("y2"))) g_y2 = tok.value;
                else if (str_eq_nocase(tok.name, STR("cx"))) g_cx = tok.value;
                else if (str_eq_nocase(tok.name, STR("cy"))) g_cy = tok.value;
                else if (str_eq_nocase(tok.name, STR("r"))) g_r = tok.value;
            } else if (is_stop && svg_grad_h_is_valid(cur_grad)) {
                svg_apply_stop_attr(tok.name, tok.value, &s_off, &s_col, &s_op);
            }
        }

        if (is_style && is_open) in_style++;
        if ((is_lg || is_rg) && p->grad_count < SVG_MAX_GRADS && attr_id.len > 0) {
            SvgGradH gh = svg_grad_h_make((u8)(++p->grad_count));
            SvgGradient *g = &p->grads[gh.v];
            mem_zero(g, sizeof(*g));
            cstr_copy(g->id, SVG_ID_CAP, attr_id);
            g->kind = is_rg ? SVG_GRAD_RADIAL : SVG_GRAD_LINEAR;
            g->units = g_units;
            f32 rw = (g_units == SVG_GRAD_USER_SPACE)
                         ? (p->has_viewbox ? p->vb_w : (p->has_doc_w ? p->doc_w : (f32)SVG_DEF_W)) : 0.0f;
            f32 rh = (g_units == SVG_GRAD_USER_SPACE)
                         ? (p->has_viewbox ? p->vb_h : (p->has_doc_h ? p->doc_h : (f32)SVG_DEF_H)) : 0.0f;
            f32 rr = (g_units == SVG_GRAD_USER_SPACE) ? (f32_min(rw, rh) * VIS_ROUND_HALF) : VIS_ROUND_HALF;
            g->x1 = g_x1.len > 0 ? svg_parse_len_ex(g_x1, 0.0f, rw, 0) : 0.0f;
            g->y1 = g_y1.len > 0 ? svg_parse_len_ex(g_y1, 0.0f, rh, 0) : 0.0f;
            g->x2 = g_x2.len > 0 ? svg_parse_len_ex(g_x2, 1.0f, rw, 0)
                                 : ((g_units == SVG_GRAD_USER_SPACE) ? rw : 1.0f);
            g->y2 = g_y2.len > 0 ? svg_parse_len_ex(g_y2, 0.0f, rh, 0) : 0.0f;
            g->cx = g_cx.len > 0 ? svg_parse_len_ex(g_cx, VIS_ROUND_HALF, rw, 0)
                                 : ((g_units == SVG_GRAD_USER_SPACE) ? (rw * VIS_ROUND_HALF) : VIS_ROUND_HALF);
            g->cy = g_cy.len > 0 ? svg_parse_len_ex(g_cy, VIS_ROUND_HALF, rh, 0)
                                 : ((g_units == SVG_GRAD_USER_SPACE) ? (rh * VIS_ROUND_HALF) : VIS_ROUND_HALF);
            g->r = g_r.len > 0 ? svg_parse_len_ex(g_r, VIS_ROUND_HALF, f32_min(rw, rh), 0) : rr;
            if (attr_href.len > 1 && attr_href.data[0] == '#') {
                SvgGradH bh = svg_find_grad(p, str_slice(attr_href, 1, attr_href.len));
                if (svg_grad_h_is_valid(bh) && p->grads[bh.v].stop_count > 0) {
                    g->stop_count = p->grads[bh.v].stop_count;
                    mem_copy(g->stops, p->grads[bh.v].stops, (usize)g->stop_count * sizeof(SvgGradStop));
                }
            }
            if (is_open) cur_grad = gh;
        } else if (is_stop && svg_grad_h_is_valid(cur_grad)) {
            if (attr_style.len > 0) {
                isize sp = 0;
                for (i32 n = 0; sp < attr_style.len && n < SVG_MAX_STYLE_PROPS; ++n) {
                    sp = svg_skip_css_ws(attr_style, sp);
                    isize ds = sp;
                    while (sp < attr_style.len && attr_style.data[sp] != ';') sp++;
                    Cut kv = str_cut(str_trim(str_slice(attr_style, ds, sp)), ':');
                    if (sp < attr_style.len && attr_style.data[sp] == ';') sp++;
                    if (kv.ok) svg_apply_stop_attr(str_trim(kv.head), str_trim(kv.tail), &s_off, &s_col, &s_op);
                }
            }
            svg_add_grad_stop(&p->grads[cur_grad.v], s_off, s_col, s_op);
        }

        SvgDefH rec_def = svg_def_h_nil();
        if (attr_id.len > 0 && !is_svg && !is_lg && !is_rg && !is_stop && !is_style &&
            !str_eq_nocase(tag, STR("defs")) && !str_eq_nocase(tag, STR("clipPath")) &&
            !str_eq_nocase(tag, STR("mask")) && !str_eq_nocase(tag, STR("filter")) &&
            p->def_count < SVG_MAX_DEFS) {
            rec_def = svg_def_h_make((u8)(++p->def_count));
            SvgDefSlice *df = &p->defs[rec_def.v];
            cstr_copy(df->id, SVG_ID_CAP, attr_id);
            df->start_off = tag_start;
            df->end_off = is_open ? 0 : svg_find_tag_gt(xr.src, xr.len, tag_start + 1);
        }
        if (is_open) {
            if (xml_depth < SVG_DEF_STACK_CAP) def_stack[xml_depth] = rec_def;
            xml_depth++;
        }
    }
}

/* ---- Pass 2: Streaming Tag Dispatcher & <use> Replay ---- */

static b32 svg_is_skip_tag(Str name, i32 use_depth) {
    static const char *const kSkip[] = {
        "defs", "style", "clipPath", "mask", "metadata", "title", "desc",
        "filter", "linearGradient", "radialGradient",
    };
    for (isize i = 0; i < countof(kSkip); ++i) {
        if (str_eq_nocase(name, str_from_cstr(kSkip[i]))) return 1;
    }
    if (use_depth == 0 && str_eq_nocase(name, STR("symbol"))) return 1;
    return 0;
}

static const SvgDefSlice *svg_find_def(const SvgParser *p, Str id) {
    if (!p || id.len <= 0) return 0;
    for (i32 i = 1; i <= p->def_count; ++i) {
        if (str_eq(id, str_from_cstr(p->defs[i].id))) return &p->defs[i];
    }
    return 0;
}

static void svg_parse_walk(SvgParser *p, Str src, SvgStyle init_st, i32 use_depth, f32 use_w, f32 use_h) {
    if (src.len <= 0 || use_depth > SVG_MAX_USE_DEPTH) return;
    i32 saved_depth = p->depth;
    i32 saved_skip = p->skip_depth;
    SvgTextState saved_txt = p->txt;
    i32 base_depth = (use_depth == 0) ? 0 : (saved_depth + 1);
    if (base_depth >= SVG_MAX_DEPTH) {
        p->was_capped = 1;
        return;
    }
    p->depth = base_depth;
    p->skip_depth = 0;
    mem_zero(&p->txt, sizeof(p->txt));
    p->txt.chunk_start = p->text_count;
    p->stack[base_depth] = init_st;

    XmlReader xr;
    xml_reader_init(&xr, src.data, src.len);
    XmlTok tok;
    b32 has_pending = 0;

    while (has_pending || xml_next(&xr, &tok)) {
        has_pending = 0;
        if (tok.kind == XML_EOF || tok.kind == XML_ERR) break;
        if (tok.kind == XML_CLOSE_TAG) {
            if (p->skip_depth > 0) p->skip_depth--;
            else {
                if (str_eq_nocase(tok.name, STR("text")) && p->txt.depth > 0) {
                    svg_text_finalize_chunk(p);
                    p->txt.depth--;
                }
                if (p->depth > base_depth) p->depth--;
            }
            continue;
        }
        if (tok.kind == XML_TEXT || tok.kind == XML_CDATA) {
            if (p->skip_depth == 0 && p->txt.depth > 0) {
                Str raw = (tok.kind == XML_CDATA) ? tok.value : xml_unescape(p->arena, tok.value);
                svg_text_emit_node(p, &p->stack[p->depth], raw);
            }
            continue;
        }
        if (tok.kind != XML_OPEN_TAG && tok.kind != XML_SELF_CLOSE_TAG) continue;

        b32 is_open = (tok.kind == XML_OPEN_TAG);
        Str tag = tok.name;
        if (p->skip_depth > 0 || svg_is_skip_tag(tag, use_depth)) {
            if (is_open) p->skip_depth++;
            while (xml_next(&xr, &tok)) {
                if (tok.kind != XML_ATTR) {
                    has_pending = 1;
                    break;
                }
            }
            continue;
        }

        SvgStyle cur = p->stack[p->depth];
        b32 is_svg = str_eq_nocase(tag, STR("svg"));
        b32 is_sym = (use_depth > 0 && str_eq_nocase(tag, STR("symbol")));
        b32 disp_none = 0;
        f32 ref_w = p->has_viewbox ? p->vb_w : (p->has_doc_w ? p->doc_w : (f32)SVG_DEF_W);
        f32 ref_h = p->has_viewbox ? p->vb_h : (p->has_doc_h ? p->doc_h : (f32)SVG_DEF_H);
        f32 ax = 0.0f;
        f32 ay = 0.0f;
        f32 aw = 0.0f;
        f32 ah = 0.0f;
        f32 arx = 0.0f;
        f32 ary = 0.0f;
        f32 acx = 0.0f;
        f32 acy = 0.0f;
        f32 ar = 0.0f;
        f32 ax1 = 0.0f;
        f32 ay1 = 0.0f;
        f32 ax2 = 0.0f;
        f32 ay2 = 0.0f;
        Str attr_d = STR_EMPTY;
        Str attr_pts = STR_EMPTY;
        Str attr_cls = STR_EMPTY;
        Str attr_id = STR_EMPTY;
        Str attr_style = STR_EMPTY;
        Str attr_href = STR_EMPTY;
        Str attr_x = STR_EMPTY;
        Str attr_y = STR_EMPTY;
        Str attr_dx = STR_EMPTY;
        Str attr_dy = STR_EMPTY;
        f32 sym_vb[SVG_RGB_ARGS_MAX] = { 0 };
        b32 has_sym_vb = 0;

        while (xml_next(&xr, &tok)) {
            if (tok.kind != XML_ATTR) {
                has_pending = 1;
                break;
            }
            if (str_eq_nocase(tok.name, STR("class"))) {
                attr_cls = tok.value;
            } else if (str_eq_nocase(tok.name, STR("id"))) {
                attr_id = str_trim(tok.value);
            } else if (str_eq_nocase(tok.name, STR("style"))) {
                attr_style = tok.value;
            } else if (str_eq_nocase(tok.name, STR("href"))) {
                attr_href = str_trim(tok.value);
            } else {
                svg_apply_attr(p, &cur, tok.name, tok.value, 0, is_svg, &disp_none);
            }
            if (is_svg) {
                p->has_svg = 1;
            } else if (is_sym && str_eq_nocase(tok.name, STR("viewBox"))) {
                isize vp = 0;
                if (svg_read_nums(tok.value, &vp, sym_vb, SVG_RGB_ARGS_MAX) &&
                    sym_vb[2] > 0.0f && sym_vb[SVG_HEX_SHORT_RGB] > 0.0f) {
                    has_sym_vb = 1;
                }
            } else if (str_eq_nocase(tok.name, STR("x"))) {
                attr_x = tok.value;
                ax = svg_parse_len_ex(tok.value, 0.0f, ref_w, 0);
            } else if (str_eq_nocase(tok.name, STR("y"))) {
                attr_y = tok.value;
                ay = svg_parse_len_ex(tok.value, 0.0f, ref_h, 0);
            } else if (str_eq_nocase(tok.name, STR("dx"))) {
                attr_dx = tok.value;
            } else if (str_eq_nocase(tok.name, STR("dy"))) {
                attr_dy = tok.value;
            } else if (str_eq_nocase(tok.name, STR("width"))) aw = svg_parse_len_ex(tok.value, 0.0f, ref_w, 0);
            else if (str_eq_nocase(tok.name, STR("height"))) ah = svg_parse_len_ex(tok.value, 0.0f, ref_h, 0);
            else if (str_eq_nocase(tok.name, STR("rx"))) arx = svg_parse_len_ex(tok.value, 0.0f, ref_w, 0);
            else if (str_eq_nocase(tok.name, STR("ry"))) ary = svg_parse_len_ex(tok.value, 0.0f, ref_h, 0);
            else if (str_eq_nocase(tok.name, STR("cx"))) acx = svg_parse_len_ex(tok.value, 0.0f, ref_w, 0);
            else if (str_eq_nocase(tok.name, STR("cy"))) acy = svg_parse_len_ex(tok.value, 0.0f, ref_h, 0);
            else if (str_eq_nocase(tok.name, STR("r"))) ar = svg_parse_len_ex(tok.value, 0.0f, f32_min(ref_w, ref_h), 0);
            else if (str_eq_nocase(tok.name, STR("x1"))) ax1 = svg_parse_len_ex(tok.value, 0.0f, ref_w, 0);
            else if (str_eq_nocase(tok.name, STR("y1"))) ay1 = svg_parse_len_ex(tok.value, 0.0f, ref_h, 0);
            else if (str_eq_nocase(tok.name, STR("x2"))) ax2 = svg_parse_len_ex(tok.value, 0.0f, ref_w, 0);
            else if (str_eq_nocase(tok.name, STR("y2"))) ay2 = svg_parse_len_ex(tok.value, 0.0f, ref_h, 0);
            else if (str_eq_nocase(tok.name, STR("d"))) attr_d = tok.value;
            else if (str_eq_nocase(tok.name, STR("points"))) attr_pts = tok.value;
        }

        svg_apply_css_rules(p, &cur, tag, attr_cls, attr_id, is_svg, &disp_none);
        if (attr_style.len > 0) svg_apply_decls(p, &cur, attr_style, is_svg, &disp_none);

        if (is_svg) p->has_svg = 1;
        if (disp_none) {
            if (is_open) p->skip_depth++;
            continue;
        }

        if (is_sym && has_sym_vb && use_w > 0.0f && use_h > 0.0f) {
            f32 sc = f32_min(use_w / sym_vb[2], use_h / sym_vb[SVG_HEX_SHORT_RGB]);
            SvgMat sm = { sc, 0.0f, 0.0f, sc, -sym_vb[0] * sc, -sym_vb[1] * sc };
            cur.mat = svg_mat_mul(cur.mat, sm);
        }

        if (str_eq_nocase(tag, STR("use"))) {
            if (attr_href.len > 1 && attr_href.data[0] == '#' && use_depth < SVG_MAX_USE_DEPTH) {
                const SvgDefSlice *df = svg_find_def(p, str_slice(attr_href, 1, attr_href.len));
                if (df && df->end_off > df->start_off) {
                    SvgStyle ust = cur;
                    if (ax != 0.0f || ay != 0.0f) {
                        SvgMat tm = { 1.0f, 0.0f, 0.0f, 1.0f, ax, ay };
                        ust.mat = svg_mat_mul(ust.mat, tm);
                    }
                    svg_parse_walk(p, str_slice(p->root_src, df->start_off, df->end_off),
                                   ust, use_depth + 1, aw, ah);
                }
            }
        } else if (str_eq_nocase(tag, STR("rect")) && aw > 0.0f && ah > 0.0f) {
            i32 s0 = p->seg_count;
            i32 csegs = (p->seg_count >= SVG_BEZ_BUDGET_HALF) ? SVG_ROUND_CORNER_N : (SVG_ROUND_CORNER_N * 2);
            vis_emit_rrect_segs(p->segs, &p->seg_count, SVG_MAX_PATH_SEGS, &p->was_capped,
                                cur.mat, ax, ay, aw, ah, arx, ary, csegs);
            b32 root_rect = (use_depth == 0 && p->depth <= 1) ? 1 : 0;
            svg_finish_shape(p, &cur, s0, 1, root_rect);
        } else if ((str_eq_nocase(tag, STR("circle")) && ar > 0.0f) ||
                   (str_eq_nocase(tag, STR("ellipse")) && arx > 0.0f && ary > 0.0f)) {
            i32 s0 = p->seg_count;
            b32 is_c = str_eq_nocase(tag, STR("circle"));
            f32 rx = is_c ? ar : arx;
            f32 ry = is_c ? ar : ary;
            i32 esegs = (p->seg_count >= SVG_BEZ_BUDGET_HALF) ? SVG_CIRCLE_SEGS : (SVG_CIRCLE_SEGS * 2);
            vis_emit_ellipse_segs(p->segs, &p->seg_count, SVG_MAX_PATH_SEGS, &p->was_capped,
                                  cur.mat, acx, acy, rx, ry, esegs);
            svg_finish_shape(p, &cur, s0, 1, 0);
        } else if (str_eq_nocase(tag, STR("line"))) {
            i32 s0 = p->seg_count;
            svg_pseg(p, cur.mat, ax1, ay1, ax2, ay2, SVG_SEG_NORMAL);
            svg_finish_shape(p, &cur, s0, 0, 0);
        } else if (str_eq_nocase(tag, STR("polyline"))) {
            svg_emit_poly(p, &cur, attr_pts, 0);
        } else if (str_eq_nocase(tag, STR("polygon"))) {
            svg_emit_poly(p, &cur, attr_pts, 1);
        } else if (str_eq_nocase(tag, STR("path"))) {
            svg_emit_path(p, &cur, attr_d);
        } else if (str_eq_nocase(tag, STR("text"))) {
            svg_text_enter(p, &cur, 0, is_open, attr_x, attr_y, attr_dx, attr_dy, ref_w, ref_h);
        } else if (str_eq_nocase(tag, STR("tspan"))) {
            svg_text_enter(p, &cur, 1, is_open, attr_x, attr_y, attr_dx, attr_dy, ref_w, ref_h);
        }

        if (is_open) {
            if (p->depth + 1 < SVG_MAX_DEPTH) {
                p->stack[++p->depth] = cur;
            } else {
                p->was_capped = 1;
                p->skip_depth++;
            }
        }
    }
    svg_text_finalize_chunk(p);
    p->depth = saved_depth;
    p->skip_depth = saved_skip;
    p->txt = saved_txt;
}

/* ---- Cached Document Parse / Free / Render API ---- */

static NoteSvgDoc *note_svg_doc_parse(Str src) {
    NoteSvgDoc *doc = (NoteSvgDoc *)os_mem_calloc(1, sizeof(NoteSvgDoc));
    if (!doc) return 0;
    doc->arena = arena_create(KB(SVG_DOC_ARENA_KB));
    doc->vb_w = (f32)SVG_DEF_W;
    doc->vb_h = (f32)SVG_DEF_H;

    isize use_len = src.len;
    b32 input_capped = 0;
    if (use_len > SVG_MAX_INPUT) {
        use_len = SVG_MAX_INPUT;
        input_capped = 1;
    }
    Str bounded = (src.data && use_len > 0) ? str_make(src.data, use_len) : STR_EMPTY;

    ArenaTemp scratch = scratch_begin(0, 0);
    SvgParser *p = arena_new(scratch.arena, SvgParser);
    p->arena = scratch.arena;
    p->root_src = bounded;
    p->was_capped = input_capped;
    p->shapes = arena_push_raw(scratch.arena, SvgShape, SVG_MAX_SHAPES);
    p->segs = arena_push_raw(scratch.arena, SvgSeg, SVG_MAX_PATH_SEGS);
    p->texts = arena_push_raw(scratch.arena, SvgTextItem, SVG_MAX_TEXTS);
    p->grads = arena_push_raw(scratch.arena, SvgGradient, SVG_MAX_GRADS + 1);
    mem_zero(&p->grads[0], sizeof(SvgGradient));
    p->rules = arena_push_raw(scratch.arena, SvgCssRule, SVG_MAX_CSS_RULES);
    p->defs = arena_push_raw(scratch.arena, SvgDefSlice, SVG_MAX_DEFS + 1);
    mem_zero(&p->defs[0], sizeof(SvgDefSlice));

    if (bounded.len > 0) {
        svg_parse_defs_pass(p, bounded);
        SvgStyle root = {
            .mat = svg_mat_ident(), .fill = rgba(0, 0, 0, RGBA_MAX), .color = rgba(0, 0, 0, RGBA_MAX),
            .has_fill = 1, .fill_rule = SVG_FILL_NONZERO,
            .stroke_w = 1.0f, .opacity = 1.0f, .fill_op = 1.0f, .stroke_op = 1.0f,
            .font_size = (f32)SVG_FONT_DEF_PX,
        };
        svg_parse_walk(p, bounded, root, 0, 0.0f, 0.0f);
    }

    f32 vb_x = 0.0f;
    f32 vb_y = 0.0f;
    f32 vb_w = (f32)SVG_DEF_W;
    f32 vb_h = (f32)SVG_DEF_H;
    if (p->has_viewbox) {
        vb_x = p->vb_x;
        vb_y = p->vb_y;
        vb_w = p->vb_w;
        vb_h = p->vb_h;
    } else if (p->has_doc_w && p->has_doc_h) {
        vb_w = p->doc_w;
        vb_h = p->doc_h;
    } else if (p->seg_count > 0) {
        f32 min_x = p->segs[0].x0;
        f32 max_x = min_x;
        f32 min_y = p->segs[0].y0;
        f32 max_y = min_y;
        for (i32 i = 0; i < p->seg_count; ++i) {
            min_x = f32_min(min_x, f32_min(p->segs[i].x0, p->segs[i].x1));
            max_x = f32_max(max_x, f32_max(p->segs[i].x0, p->segs[i].x1));
            min_y = f32_min(min_y, f32_min(p->segs[i].y0, p->segs[i].y1));
            max_y = f32_max(max_y, f32_max(p->segs[i].y0, p->segs[i].y1));
        }
        vb_x = min_x;
        vb_y = min_y;
        vb_w = f32_max(1.0f, max_x - min_x);
        vb_h = f32_max(1.0f, max_y - min_y);
    }

    if (!p->has_doc_bg && p->first_is_root_rect && p->shape_count > 0) {
        const SvgShape *r0 = &p->shapes[0];
        f32 tol = f32_max(vb_w, vb_h) * SVG_BG_RECT_TOL + 1.0f;
        if ((r0->flags & SVG_SHAPE_F_HAS_FILL) && svg_grad_h_is_nil(r0->fill_grad) && r0->fill.a >= SVG_OPAQUE_BG_MIN &&
            r0->bx0 <= vb_x + tol && r0->by0 <= vb_y + tol &&
            r0->bx1 >= vb_x + vb_w - tol && r0->by1 >= vb_y + vb_h - tol) {
            p->has_doc_bg = 1;
            p->doc_bg_rgb = ((u32)r0->fill.r << SVG_RGB_SHIFT_R) |
                            ((u32)r0->fill.g << SVG_RGB_SHIFT_G) | (u32)r0->fill.b;
        }
    }

    doc->vb_x = vb_x;
    doc->vb_y = vb_y;
    doc->vb_w = vb_w;
    doc->vb_h = vb_h;
    doc->has_svg = p->has_svg;
    doc->was_capped = p->was_capped;
    doc->has_doc_bg = p->has_doc_bg;
    doc->doc_bg_rgb = p->doc_bg_rgb;
    doc->shape_count = p->shape_count;
    doc->seg_count = p->seg_count;
    doc->text_count = p->text_count;
    doc->grad_count = p->grad_count;

    if (doc->shape_count > 0) {
        doc->shapes = arena_push_raw(&doc->arena, SvgShape, doc->shape_count);
        mem_copy(doc->shapes, p->shapes, (usize)doc->shape_count * sizeof(SvgShape));
    }
    if (doc->seg_count > 0) {
        doc->segs = arena_push_raw(&doc->arena, SvgSeg, doc->seg_count);
        mem_copy(doc->segs, p->segs, (usize)doc->seg_count * sizeof(SvgSeg));
    }
    if (doc->grad_count > 0) {
        doc->grads = arena_push_raw(&doc->arena, SvgGradient, doc->grad_count + 1);
        mem_copy(doc->grads, p->grads, (usize)(doc->grad_count + 1) * sizeof(SvgGradient));
    }
    if (doc->text_count > 0) {
        doc->texts = arena_push_raw(&doc->arena, SvgTextItem, doc->text_count);
        for (i32 i = 0; i < doc->text_count; ++i) {
            doc->texts[i] = p->texts[i];
            doc->texts[i].text = str_clone(&doc->arena, p->texts[i].text);
        }
    }

    scratch_end(scratch);
    return doc;
}

static void note_svg_doc_free(NoteSvgDoc *doc) {
    if (!doc) return;
    arena_destroy(&doc->arena);
    os_mem_free(doc);
}

static inline Color svg_eval_grad_px(const SvgGradient *g, const SvgShape *sh, f32 ux, f32 uy) {
    f32 px = ux;
    f32 py = uy;
    if (g->units == SVG_GRAD_OBJ_BBOX) {
        px = (ux - sh->bx0) / f32_max(VIS_EPS, sh->bx1 - sh->bx0);
        py = (uy - sh->by0) / f32_max(VIS_EPS, sh->by1 - sh->by0);
    }
    f32 t = 0.0f;
    if (g->kind == SVG_GRAD_RADIAL) {
        f32 dx = px - g->cx;
        f32 dy = py - g->cy;
        t = (g->r > VIS_EPS) ? (draw_f32_sqrt(dx * dx + dy * dy) / g->r) : 1.0f;
    } else {
        f32 dx = g->x2 - g->x1;
        f32 dy = g->y2 - g->y1;
        f32 len2 = dx * dx + dy * dy;
        t = (len2 > VIS_EPS) ? (((px - g->x1) * dx + (py - g->y1) * dy) / len2) : 0.0f;
    }
    Color gc = svg_eval_grad_t(g, f32_clamp(0.0f, t, 1.0f));
    u32 a = (((u32)gc.a * (u32)sh->fill.a + SWAR_ROUND) * DRAW_DIV255_MUL) >> DRAW_SHIFT_R;
    gc.a = (u8)u32_min(a, (u32)RGBA_MAX);
    return gc;
}

static inline void svg_cov_accum_span(u16 *cov_row, i32 cx0, i32 cx1, f32 x_l, f32 x_r,
                                      i32 *io_min_x, i32 *io_max_x) {
    f32 xl = f32_max((f32)cx0, x_l);
    f32 xr = f32_min((f32)cx1, x_r);
    if (xr <= xl) return;
    i32 ix0 = i32_max(cx0, (i32)f32_floor(xl));
    i32 ix1 = i32_min(cx1 - 1, (i32)f32_ceil(xr) - 1);
    if (ix0 > ix1) return;
    if (ix0 < *io_min_x) *io_min_x = ix0;
    if (ix1 > *io_max_x) *io_max_x = ix1;
    if (ix0 == ix1) {
        cov_row[ix0] = (u16)(cov_row[ix0] + (u16)((xr - xl) * VIS_AA_SUB_SCALE + VIS_ROUND_HALF));
        return;
    }
    cov_row[ix0] = (u16)(cov_row[ix0] + (u16)(((f32)(ix0 + 1) - xl) * VIS_AA_SUB_SCALE + VIS_ROUND_HALF));
    for (i32 x = ix0 + 1; x < ix1; ++x) cov_row[x] = (u16)(cov_row[x] + SVG_AA_SUB_WEIGHT);
    cov_row[ix1] = (u16)(cov_row[ix1] + (u16)((xr - (f32)ix1) * VIS_AA_SUB_SCALE + VIS_ROUND_HALF));
}

static void svg_fill_shape_aa(SwCanvas *c, const SvgShape *sh, const SvgSeg *segs,
                              const SvgGradient *grad, f32 scale, f32 off_x, f32 off_y,
                              f32 *xs_buf, i8 *dir_buf, u16 *cov_row) {
    if (!c || !c->pixels || !sh || sh->seg_count <= 0 || sh->fill.a == 0 ||
        !(scale > 0.0f) || off_x != off_x || off_y != off_y) return;
    f32 min_y = vis_clamp_coord(sh->by0 * scale + off_y);
    f32 max_y = vis_clamp_coord(sh->by1 * scale + off_y);
    i32 iy0 = i32_max(c->clip.y, (i32)f32_floor(min_y));
    i32 iy1 = i32_min(c->clip.y + c->clip.h - 1, (i32)f32_ceil(max_y));
    if (iy0 > iy1) return;

    i32 cx0 = c->clip.x;
    i32 cx1 = c->clip.x + c->clip.w;
    f32 inv_scale = 1.0f / scale;
    u32 solid = color_pack_xrgb(sh->fill);
    u32 s_rb = ((u32)sh->fill.r << DRAW_SHIFT_R) | (u32)sh->fill.b;

    for (i32 y = iy0; y <= iy1; ++y) {
        i32 rmin = cx1;
        i32 rmax = cx0 - 1;
        for (i32 sub = 0; sub < SVG_AA_SUB_Y; ++sub) {
            f32 py = (f32)y + ((f32)sub + VIS_ROUND_HALF) * VIS_AA_SUB_STEP;
            i32 nx = 0;
            for (i32 i = 0; i < sh->seg_count && nx < SVG_SCAN_X_CAP; ++i) {
                f32 y0 = segs[i].y0 * scale + off_y;
                f32 y1 = segs[i].y1 * scale + off_y;
                if ((y0 <= py && y1 > py) || (y1 <= py && y0 > py)) {
                    f32 x0 = segs[i].x0 * scale + off_x;
                    f32 x1 = segs[i].x1 * scale + off_x;
                    f32 ix = vis_clamp_coord(x0 + (py - y0) * (x1 - x0) / (y1 - y0));
                    i8 d = (y1 > y0) ? (i8)1 : (i8)-1;
                    i32 j = nx++;
                    while (j > 0 && xs_buf[j - 1] > ix) {
                        xs_buf[j] = xs_buf[j - 1];
                        dir_buf[j] = dir_buf[j - 1];
                        j--;
                    }
                    xs_buf[j] = ix;
                    dir_buf[j] = d;
                }
            }
            if (sh->flags & SVG_SHAPE_F_EVENODD) {
                for (i32 k = 0; k + 1 < nx; k += 2) {
                    svg_cov_accum_span(cov_row, cx0, cx1, xs_buf[k], xs_buf[k + 1], &rmin, &rmax);
                }
            } else {
                i32 wind = 0;
                f32 xl = 0.0f;
                for (i32 k = 0; k < nx; ++k) {
                    i32 prev = wind;
                    wind += (i32)dir_buf[k];
                    if (prev == 0 && wind != 0) xl = xs_buf[k];
                    else if (prev != 0 && wind == 0) {
                        svg_cov_accum_span(cov_row, cx0, cx1, xl, xs_buf[k], &rmin, &rmax);
                    }
                }
            }
        }
        if (rmin > rmax) continue;
        u32 *row = c->pixels + (usize)y * (usize)c->w;
        f32 uy = ((f32)y + VIS_ROUND_HALF - off_y) * inv_scale;
        for (i32 x = rmin; x <= rmax; ++x) {
            u32 cv = cov_row[x];
            cov_row[x] = 0;
            if (cv == 0u) continue;
            if (cv > (u32)SVG_AA_FULL_COV) cv = (u32)SVG_AA_FULL_COV;
            if (!grad) {
                if (cv == (u32)SVG_AA_FULL_COV && sh->fill.a == RGBA_MAX) {
                    row[x] = solid;
                } else {
                    u32 a = (cv == (u32)SVG_AA_FULL_COV)
                                ? (u32)sh->fill.a
                                : (((u32)sh->fill.a * cv + (u32)SVG_AA_HALF_COV) >> SVG_AA_SHIFT);
                    if (a >= RGBA_MAX) row[x] = solid;
                    else if (a > 0u) row[x] = blend_xrgb_rb(row[x], s_rb, sh->fill.g, a);
                }
            } else {
                f32 ux = ((f32)x + VIS_ROUND_HALF - off_x) * inv_scale;
                Color gc = svg_eval_grad_px(grad, sh, ux, uy);
                u32 a = (cv == (u32)SVG_AA_FULL_COV)
                            ? (u32)gc.a
                            : (((u32)gc.a * cv + (u32)SVG_AA_HALF_COV) >> SVG_AA_SHIFT);
                if (a >= RGBA_MAX) row[x] = color_pack_xrgb(gc);
                else if (a > 0u) row[x] = blend_xrgb(row[x], gc.r, gc.g, gc.b, a);
            }
        }
    }
}

static void svg_draw_background(SwCanvas *dst, const NoteSvgDoc *doc, const NoteSvgViewOpts *opt) {
    NoteSvgBgMode mode = opt ? opt->bg_mode : SVG_BG_AUTO;
    b32 dark = opt ? opt->dark_theme : 0;
    if (mode == SVG_BG_CHECK) {
        u8 ca = (u8)(dark ? SVG_CHECK_DARK_A : SVG_CHECK_LIGHT_A);
        u8 cb = (u8)(dark ? SVG_CHECK_DARK_B : SVG_CHECK_LIGHT_B);
        vis_draw_checkerboard(dst, rect_make(0, 0, dst->w, dst->h), SVG_CHECK_CELL,
                              rgba(ca, ca, (u8)(ca + SVG_HEX_SHORT_RGBA), RGBA_MAX),
                              rgba(cb, cb, (u8)(cb + SVG_HEX_SHORT_RGBA), RGBA_MAX));
        return;
    }
    Color bg = rgb_hex(dark ? SVG_BG_AUTO_DARK : SVG_BG_AUTO_LIGHT);
    if (mode == SVG_BG_AUTO) {
        if (doc && doc->has_doc_bg) bg = rgb_hex(doc->doc_bg_rgb);
    } else if (mode == SVG_BG_WHITE) {
        bg = rgb_hex(SVG_BG_WHITE_RGB);
    } else if (mode == SVG_BG_DARK) {
        bg = rgb_hex(SVG_BG_DARK_RGB);
    } else if (mode == SVG_BG_CUSTOM) {
        bg = rgb_hex(opt ? opt->custom_bg_rgb : 0u);
    }
    draw_rect_fill(dst, rect_make(0, 0, dst->w, dst->h), bg);
}

static inline i32 svg_text_baseline_y(i32 py, OS_FontMetrics fm, u8 baseline) {
    if (baseline == SVG_TEXT_BASE_MID) return py - fm.line_height / 2;
    if (baseline == SVG_TEXT_BASE_HANG) return py;
    if (baseline == SVG_TEXT_BASE_AFTER) return py - fm.line_height;
    return py - fm.ascent;
}

static i32 svg_text_measure_26_6(const OS_FontPage *pg, OS_FontStyle fstyle, i32 ref_px, Str text) {
    i32 pen = 0;
    u32 prev_cp = 0u;
    const u8 *p = text.data;
    const u8 *end = text.data + text.len;
    while (p < end) {
        u8 b0 = *p;
        u32 cp = 0u;
        b32 is_ascii = (pg && b0 >= ASCII_SPACE && b0 < ASCII_END) ? 1 : 0;
        if (is_ascii) {
            cp = (u32)b0;
            p++;
            if (prev_cp >= ASCII_SPACE && prev_cp < ASCII_END) {
                pen += (i32)pg->ascii_kern_26_6[prev_cp - ASCII_SPACE][cp - ASCII_SPACE];
            } else if (prev_cp != 0u) {
                pen += os_font_kerning_26_6(fstyle, ref_px, prev_cp, cp);
            }
            i32 a = (i32)pg->ascii_adv_26_6[cp - ASCII_SPACE];
            if (a > 0) {
                pen += a;
            } else {
                OS_Glyph g = os_font_glyph_subpx(fstyle, ref_px, cp, 0);
                pen += (g.adv_26_6 > 0) ? g.adv_26_6 : (g.advance << OS_FONT_ADV_SHIFT);
            }
        } else {
            cp = utf8_next(&p, end);
            if (prev_cp != 0u) pen += os_font_kerning_26_6(fstyle, ref_px, prev_cp, cp);
            OS_Glyph g = os_font_glyph_subpx(fstyle, ref_px, cp, 0);
            pen += (g.adv_26_6 > 0) ? g.adv_26_6 : (g.advance << OS_FONT_ADV_SHIFT);
        }
        prev_cp = cp;
    }
    return pen;
}

static void svg_draw_text_scaled(SwCanvas *dst, OS_FontStyle fstyle, i32 ref_px, f32 fs,
                                 f32 fx, f32 fy, i32 anchor, u8 baseline, Str text, Color col) {
    const OS_FontPage *pg = os_font_page(fstyle, ref_px);
    OS_FontMetrics fm = pg ? pg->metrics : os_font_metrics(fstyle, ref_px);
    if (fm.line_height <= 0 || ref_px <= 0 || !(fs > 0.0f)) return;
    f32 ratio = fs / (f32)ref_px;
    f32 base_y = fy;
    if (baseline == SVG_TEXT_BASE_MID) {
        base_y = fy + ((f32)fm.ascent - (f32)fm.line_height * VIS_ROUND_HALF) * ratio;
    } else if (baseline == SVG_TEXT_BASE_HANG) {
        base_y = fy + (f32)fm.ascent * ratio;
    } else if (baseline == SVG_TEXT_BASE_AFTER) {
        base_y = fy - (f32)(fm.line_height - fm.ascent) * ratio;
    }
    f32 top_y = base_y - (f32)fm.ascent * ratio;
    f32 bot_y = top_y + (f32)fm.line_height * ratio;
    if (bot_y + 1.0f < (f32)dst->clip.y || top_y - 1.0f >= (f32)(dst->clip.y + dst->clip.h)) return;

    i32 total_26_6 = svg_text_measure_26_6(pg, fstyle, ref_px, text);
    f32 dw_f = ((f32)total_26_6 / (f32)OS_FONT_ADV_UNIT) * ratio;
    f32 start_x = fx;
    if (anchor == SVG_TEXT_ANCH_MID) start_x -= dw_f * VIS_ROUND_HALF;
    else if (anchor == SVG_TEXT_ANCH_END) start_x -= dw_f;
    if (start_x + dw_f + fs < (f32)dst->clip.x || start_x - fs >= (f32)(dst->clip.x + dst->clip.w)) return;

    u32 solid = color_pack_xrgb(col);
    i32 pen_26_6 = 0;
    u32 prev_cp = 0u;
    const u8 *p = text.data;
    const u8 *end = text.data + text.len;
    while (p < end) {
        u8 b0 = *p;
        u32 cp = 0u;
        b32 is_ascii = (pg && b0 >= ASCII_SPACE && b0 < ASCII_END) ? 1 : 0;
        if (is_ascii) {
            cp = (u32)b0;
            p++;
            if (prev_cp >= ASCII_SPACE && prev_cp < ASCII_END) {
                pen_26_6 += (i32)pg->ascii_kern_26_6[prev_cp - ASCII_SPACE][cp - ASCII_SPACE];
            } else if (prev_cp != 0u) {
                pen_26_6 += os_font_kerning_26_6(fstyle, ref_px, prev_cp, cp);
            }
        } else {
            cp = utf8_next(&p, end);
            if (prev_cp != 0u) pen_26_6 += os_font_kerning_26_6(fstyle, ref_px, prev_cp, cp);
        }
        OS_Glyph g = (is_ascii && pg->ascii_subpx_ready[0][cp - ASCII_SPACE])
                         ? pg->ascii_subpx[0][cp - ASCII_SPACE]
                         : os_font_glyph_subpx(fstyle, ref_px, cp, 0);
        if (g.alpha && g.w > 0 && g.h > 0) {
            f32 gx0 = start_x + ((f32)pen_26_6 / (f32)OS_FONT_ADV_UNIT + (f32)g.left) * ratio;
            f32 gy0 = base_y - (f32)g.top * ratio;
            if (ratio > 1.0f) svg_blit_glyph_up(dst, &g, gx0, gy0, ratio, col, solid);
            else svg_blit_glyph_down(dst, &g, gx0, gy0, ratio, col, solid);
        }
        pen_26_6 += (g.adv_26_6 > 0) ? g.adv_26_6 : (g.advance << OS_FONT_ADV_SHIFT);
        prev_cp = cp;
    }
}

static void note_svg_doc_render(const NoteSvgDoc *doc, SwCanvas *dst,
                                const NoteSvgViewOpts *opt, NoteSvgStats *out_stats) {
    if (out_stats) mem_zero(out_stats, sizeof(*out_stats));
    if (!dst || !dst->pixels || dst->w <= 0 || dst->h <= 0) return;

    svg_draw_background(dst, doc, opt);
    if (!doc) return;

    f32 vb_x = doc->vb_x;
    f32 vb_y = doc->vb_y;
    f32 vb_w = doc->vb_w;
    f32 vb_h = doc->vb_h;
    f32 fit_scale = f32_min((f32)i32_max(1, dst->w - SVG_FIT_PAD_PX * 2) / f32_max(VIS_EPS, vb_w),
                            (f32)i32_max(1, dst->h - SVG_FIT_PAD_PX * 2) / f32_max(VIS_EPS, vb_h));
    if (!(fit_scale == fit_scale && fit_scale > 0.0f)) fit_scale = 1.0f;

    f32 zoom = (opt && opt->zoom == opt->zoom && opt->zoom > 0.0f)
                   ? f32_clamp(SVG_ZOOM_MIN, opt->zoom, SVG_ZOOM_MAX) : 1.0f;
    f32 pan_x = (opt && opt->pan_x == opt->pan_x) ? opt->pan_x : 0.0f;
    f32 pan_y = (opt && opt->pan_y == opt->pan_y) ? opt->pan_y : 0.0f;
    f32 scale = fit_scale * zoom;
    f32 off_x = (f32)dst->w * VIS_ROUND_HALF + pan_x - (vb_x + vb_w * VIS_ROUND_HALF) * scale;
    f32 off_y = (f32)dst->h * VIS_ROUND_HALF + pan_y - (vb_y + vb_h * VIS_ROUND_HALF) * scale;
    if (!(scale == scale && scale > 0.0f && off_x == off_x && off_y == off_y)) {
        scale = 1.0f;
        off_x = 0.0f;
        off_y = 0.0f;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    f32 *xs_buf = arena_push_raw(scratch.arena, f32, SVG_SCAN_X_CAP);
    i8 *dir_buf = arena_push_raw(scratch.arena, i8, SVG_SCAN_X_CAP);
    u16 *cov_row = arena_push(scratch.arena, u16, dst->w);

    for (i32 i = 0; i < doc->shape_count; ++i) {
        const SvgShape *sh = &doc->shapes[i];
        const SvgSeg *segs = doc->segs + sh->seg_start;
        if ((sh->flags & SVG_SHAPE_F_HAS_FILL) && sh->fill.a > 0) {
            const SvgGradient *grad = BASE_HANDLE_VALID_IN(sh->fill_grad, doc->grad_count)
                                          ? &doc->grads[sh->fill_grad.v] : 0;
            svg_fill_shape_aa(dst, sh, segs, grad, scale, off_x, off_y, xs_buf, dir_buf, cov_row);
        }
        if ((sh->flags & SVG_SHAPE_F_HAS_STROKE) && sh->stroke.a > 0) {
            f32 sw = f32_clamp(VIS_STROKE_MIN_PX, sh->stroke_w * scale, VIS_STROKE_MAX_PX);
            for (i32 j = 0; j < sh->seg_count; ++j) {
                if (segs[j].kind == SVG_SEG_CLOSE_FILL) continue;
                vis_draw_line_fast(dst, segs[j].x0 * scale + off_x, segs[j].y0 * scale + off_y,
                                   segs[j].x1 * scale + off_x, segs[j].y1 * scale + off_y, sw, sh->stroke);
            }
        }
    }

    for (i32 i = 0; i < doc->text_count; ++i) {
        const SvgTextItem *ti = &doc->texts[i];
        if (ti->col.a == 0 || ti->text.len <= 0) continue;
        f32 fx = ti->x * scale + off_x;
        f32 fy = ti->y * scale + off_y;
        f32 fs = ti->font_size * scale;
        if (!(fx == fx && fy == fy && fs == fs) ||
            f32_abs(fx) > SVG_TEXT_COORD_MAX || f32_abs(fy) > SVG_TEXT_COORD_MAX ||
            fs < SVG_FONT_SKIP_PX || fs > SVG_TEXT_COORD_MAX) continue;
        OS_FontStyle fstyle = (ti->font_style < OS_FONT_COUNT) ? (OS_FontStyle)ti->font_style : OS_FONT_REGULAR;
        if (fs < (f32)SVG_FONT_OS_MIN_PX) {
            svg_draw_text_scaled(dst, fstyle, SVG_FONT_SCALE_REF, fs, fx, fy,
                                 ti->anchor, ti->baseline, ti->text, ti->col);
            continue;
        }
        if (fs > (f32)SVG_FONT_MAX_PX) {
            svg_draw_text_scaled(dst, fstyle, SVG_FONT_MAX_PX, fs, fx, fy,
                                 ti->anchor, ti->baseline, ti->text, ti->col);
            continue;
        }
        i32 fpx = i32_clamp(SVG_FONT_OS_MIN_PX, (i32)f32_floor(fs + VIS_ROUND_HALF), SVG_FONT_MAX_PX);
        OS_FontMetrics fm = os_font_metrics(fstyle, fpx);
        i32 tx = (i32)f32_floor(fx + VIS_ROUND_HALF);
        i32 ty = svg_text_baseline_y((i32)f32_floor(fy + VIS_ROUND_HALF), fm, ti->baseline);
        i32 tw = os_text_width(fstyle, fpx, ti->text);
        if (ti->anchor == SVG_TEXT_ANCH_MID) tx -= tw / 2;
        else if (ti->anchor == SVG_TEXT_ANCH_END) tx -= tw;
        if (tx + tw >= dst->clip.x && tx < dst->clip.x + dst->clip.w &&
            ty + fm.line_height >= dst->clip.y && ty < dst->clip.y + dst->clip.h) {
            draw_text(dst, fstyle, fpx, tx, ty, ti->text, ti->col);
        }
    }

    if (out_stats) {
        out_stats->vb_w = vb_w;
        out_stats->vb_h = vb_h;
        out_stats->shape_count = doc->shape_count;
        out_stats->seg_count = doc->seg_count;
        out_stats->was_capped = doc->was_capped;
        out_stats->has_svg = doc->has_svg;
        out_stats->fit_scale = fit_scale;
        out_stats->has_doc_bg = doc->has_doc_bg;
        out_stats->doc_bg_rgb = doc->doc_bg_rgb;
    }
    scratch_end(scratch);
}

static void note_svg_render(Str src, SwCanvas *dst, b32 dark_theme, NoteSvgStats *out_stats) {
    NoteSvgDoc *doc = note_svg_doc_parse(src);
    NoteSvgViewOpts opt = {
        .zoom = 1.0f,
        .bg_mode = SVG_BG_CHECK,
        .dark_theme = dark_theme,
    };
    note_svg_doc_render(doc, dst, &opt, out_stats);
    note_svg_doc_free(doc);
}
