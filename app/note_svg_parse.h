#pragma once

/*
 * app/note_svg_parse.h — Pure-C11 SVG Parser State, CSS Selectors & Path Flattener.
 *
 * Included by app/note_svg_preview.h. Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_svg_ext.h"

typedef struct {
    i32    depth;
    f32    cur_x;
    f32    cur_y;
    i32    chunk_start;
    i32    chunk_anchor;
    f32    chunk_x0;
    SvgMat chunk_mat;
    b32    chunk_has_text;
    f32    pending_space_w;
} SvgTextState;

typedef struct {
    Arena       *arena;
    Str          root_src;
    SvgStyle     stack[SVG_MAX_DEPTH];
    i32          depth;
    i32          skip_depth;
    i32          shape_count;
    i32          seg_count;
    i32          text_count;
    i32          grad_count;
    i32          rule_count;
    i32          def_count;
    SvgShape    *shapes;
    SvgSeg      *segs;
    SvgTextItem *texts;
    SvgGradient *grads;
    SvgCssRule  *rules;
    SvgDefSlice *defs;
    b32          has_svg;
    b32          has_viewbox;
    b32          has_doc_w;
    b32          has_doc_h;
    b32          was_capped;
    b32          has_doc_bg;
    b32          first_is_root_rect;
    u32          doc_bg_rgb;
    f32          vb_x, vb_y, vb_w, vb_h;
    f32          doc_w, doc_h;
    SvgTextState txt;
} SvgParser;

/* ---- CSS Units, Transforms, Selectors & Attributes ---- */

static f32 svg_parse_len_font(Str s, f32 def_val, f32 pct_ref, f32 font_size, b32 *out_is_pct) {
    if (out_is_pct) *out_is_pct = 0;
    Str t = str_trim(s);
    isize p = 0;
    f32 v = def_val;
    if (!vis_parse_num_token(t, &p, &v)) return def_val;
    isize us = p;
    if (p < t.len && t.data[p] == '%') {
        p++;
    } else {
        while (p < t.len && ascii_is_alpha(t.data[p])) p++;
    }
    Str u = str_slice(t, us, p);
    if (u.len <= 0 || str_eq_nocase(u, STR("px"))) return v;
    if (u.data[0] == '%') {
        if (out_is_pct) *out_is_pct = 1;
        return (pct_ref > 0.0f) ? (v * pct_ref / VIS_PCT_DIV) : (v / VIS_PCT_DIV);
    }
    if (str_eq_nocase(u, STR("pt"))) return v * SVG_UNIT_PT_PX;
    if (str_eq_nocase(u, STR("pc"))) return v * SVG_UNIT_PC_PX;
    if (str_eq_nocase(u, STR("in"))) return v * SVG_UNIT_IN_PX;
    if (str_eq_nocase(u, STR("cm"))) return v * SVG_UNIT_CM_PX;
    if (str_eq_nocase(u, STR("mm"))) return v * SVG_UNIT_MM_PX;
    f32 em_px = (font_size > 0.0f) ? font_size : SVG_UNIT_EM_PX;
    if (str_eq_nocase(u, STR("em"))) return v * em_px;
    if (str_eq_nocase(u, STR("ex"))) return v * em_px * SVG_UNIT_EX_MUL;
    if (str_eq_nocase(u, STR("rem"))) return v * SVG_UNIT_EM_PX;
    return v;
}

static f32 svg_parse_len_ex(Str s, f32 def_val, f32 pct_ref, b32 *out_is_pct) {
    return svg_parse_len_font(s, def_val, pct_ref, SVG_UNIT_EM_PX, out_is_pct);
}

static f32 svg_parse_len(Str s, f32 def_val) {
    return svg_parse_len_font(s, def_val, 0.0f, SVG_UNIT_EM_PX, 0);
}

static f32 svg_parse_text_len(Str s, f32 def_val, f32 font_size, f32 ref_len) {
    return svg_parse_len_font(s, def_val, ref_len, font_size, 0);
}

static inline OS_FontStyle svg_resolve_font_style(u8 flags) {
    if (flags & SVG_FONT_FLAG_MONO) return OS_FONT_MONO;
    if ((flags & SVG_FONT_FLAG_BOLD) && (flags & SVG_FONT_FLAG_ITALIC)) return OS_FONT_BOLD_ITALIC;
    if (flags & SVG_FONT_FLAG_BOLD) return OS_FONT_BOLD;
    if (flags & SVG_FONT_FLAG_ITALIC) return OS_FONT_ITALIC;
    return OS_FONT_REGULAR;
}

static b32 svg_is_mono_family(Str val) {
    static const char *const kMono[] = {
        "mono", "courier", "consolas", "menlo", "monaco", "fira code", "jetbrains", "source code",
    };
    for (isize i = 0; i < countof(kMono); ++i) {
        if (str_contains_nocase(val, str_from_cstr(kMono[i]))) return 1;
    }
    return 0;
}

static void svg_apply_font_weight(SvgStyle *st, Str val) {
    if (str_eq_nocase(val, STR("bold")) || str_eq_nocase(val, STR("bolder"))) {
        st->font_flags |= SVG_FONT_FLAG_BOLD;
    } else if (str_eq_nocase(val, STR("normal")) || str_eq_nocase(val, STR("lighter"))) {
        st->font_flags &= (u8)~SVG_FONT_FLAG_BOLD;
    } else {
        isize np = 0;
        f32 w = 0.0f;
        if (vis_parse_num_token(val, &np, &w)) {
            if (w >= (f32)SVG_FONT_BOLD_MIN) st->font_flags |= SVG_FONT_FLAG_BOLD;
            else st->font_flags &= (u8)~SVG_FONT_FLAG_BOLD;
        }
    }
}

static void svg_apply_font_shorthand(SvgStyle *st, Str val) {
    isize p = 0;
    while (p < val.len) {
        while (p < val.len && ascii_is_space(val.data[p])) p++;
        if (p >= val.len) break;
        isize s = p;
        while (p < val.len && !ascii_is_space(val.data[p])) p++;
        Str tok = str_slice(val, s, p);
        if (str_eq_nocase(tok, STR("italic")) || str_starts_with_nocase(tok, STR("oblique"))) {
            st->font_flags |= SVG_FONT_FLAG_ITALIC;
        } else if (str_eq_nocase(tok, STR("bold")) || str_eq_nocase(tok, STR("bolder"))) {
            st->font_flags |= SVG_FONT_FLAG_BOLD;
        } else if (ascii_is_digit(tok.data[0]) || tok.data[0] == '.') {
            Cut sl = str_cut(tok, '/');
            Str sz = sl.ok ? sl.head : tok;
            f32 nv = svg_parse_len_font(sz, 0.0f, st->font_size, st->font_size, 0);
            if (nv > 0.0f) {
                if (sz.len == tok.len && nv >= (f32)SVG_FONT_BOLD_MIN &&
                    ascii_is_digit(sz.data[sz.len - 1])) {
                    st->font_flags |= SVG_FONT_FLAG_BOLD;
                } else {
                    st->font_size = f32_max(SVG_FONT_USER_MIN, nv);
                    Str fam = str_trim(str_slice(val, p, val.len));
                    if (fam.len > 0) {
                        if (svg_is_mono_family(fam)) st->font_flags |= SVG_FONT_FLAG_MONO;
                        else st->font_flags &= (u8)~SVG_FONT_FLAG_MONO;
                    }
                    break;
                }
            }
        }
    }
}

static void svg_apply_transform(SvgStyle *st, Str xform) {
    isize p = 0;
    while (p < xform.len) {
        while (p < xform.len && (ascii_is_space(xform.data[p]) || xform.data[p] == ',')) p++;
        isize ns = p;
        while (p < xform.len && ascii_is_alpha(xform.data[p])) p++;
        Str fn = str_slice(xform, ns, p);
        while (p < xform.len && ascii_is_space(xform.data[p])) p++;
        if (p >= xform.len || xform.data[p] != '(') break;
        isize args_s = ++p;
        while (p < xform.len && xform.data[p] != ')') p++;
        Str args = str_slice(xform, args_s, p);
        if (p < xform.len && xform.data[p] == ')') p++;

        f32 av[SVG_MAT_ARGS_MAX] = { 0 };
        isize ap = 0;
        i32 ac = 0;
        while (ac < SVG_MAT_ARGS_MAX && vis_parse_num_token(args, &ap, &av[ac])) ac++;
        SvgMat m = svg_mat_ident();
        if (str_eq_nocase(fn, STR("translate")) && ac >= 1) {
            m.e = av[0];
            m.f = (ac >= 2) ? av[1] : 0.0f;
        } else if (str_eq_nocase(fn, STR("scale")) && ac >= 1) {
            m.a = av[0];
            m.d = (ac >= 2) ? av[1] : av[0];
        } else if (str_eq_nocase(fn, STR("rotate")) && ac >= 1) {
            f32 sn = 0.0f;
            f32 cs = 1.0f;
            vis_sincos(av[0] * VIS_DEG_TO_RAD, &sn, &cs);
            m.a = cs;
            m.b = sn;
            m.c = -sn;
            m.d = cs;
            if (ac >= SVG_HEX_SHORT_RGB) {
                m.e = av[1] - cs * av[1] + sn * av[2];
                m.f = av[2] - sn * av[1] - cs * av[2];
            }
        } else if (str_eq_nocase(fn, STR("skewX")) && ac >= 1) {
            m.c = vis_tan(av[0] * VIS_DEG_TO_RAD);
        } else if (str_eq_nocase(fn, STR("skewY")) && ac >= 1) {
            m.b = vis_tan(av[0] * VIS_DEG_TO_RAD);
        } else if (str_eq_nocase(fn, STR("matrix")) && ac >= SVG_MAT_ARGS_MAX) {
            m.a = av[0];
            m.b = av[1];
            m.c = av[2];
            m.d = av[SVG_HEX_SHORT_RGB];
            m.e = av[SVG_MAT_E_IDX];
            m.f = av[SVG_MAT_F_IDX];
        }
        st->mat = svg_mat_mul(st->mat, m);
    }
}

static SvgGradH svg_find_grad(const SvgParser *p, Str id) {
    if (!p || id.len <= 0) return svg_grad_h_nil();
    for (i32 i = 1; i <= p->grad_count; ++i) {
        if (str_eq(id, str_from_cstr(p->grads[i].id))) return svg_grad_h_make((u8)i);
    }
    return svg_grad_h_nil();
}

static Str svg_strip_important(Str v) {
    v = str_trim(v);
    Str imp = STR("!important");
    if (str_ends_with_nocase(v, imp)) v = str_trim(str_slice(v, 0, v.len - imp.len));
    return v;
}

static void svg_apply_paint(const SvgParser *p, SvgStyle *st, b32 is_fill, Str val) {
    Str url_id = STR_EMPTY;
    Str fb = STR_EMPTY;
    if (vis_parse_url_id(val, &url_id, &fb)) {
        SvgGradH gh = svg_find_grad(p, url_id);
        if (svg_grad_h_is_valid(gh)) {
            Color mid = svg_eval_grad_t(&p->grads[gh.v], VIS_ROUND_HALF);
            if (is_fill) {
                st->has_fill = 1;
                st->fill_grad = gh;
                st->fill_cur_col = 0;
                st->fill = mid;
            } else {
                st->has_stroke = 1;
                st->stroke_grad = gh;
                st->stroke_cur_col = 0;
                st->stroke = mid;
            }
            return;
        }
        if (fb.len > 0) val = fb;
    }
    if (str_eq_nocase(val, STR("currentColor"))) {
        if (is_fill) {
            st->has_fill = 1;
            st->fill_grad = svg_grad_h_nil();
            st->fill_cur_col = 1;
            st->fill = st->color;
        } else {
            st->has_stroke = 1;
            st->stroke_grad = svg_grad_h_nil();
            st->stroke_cur_col = 1;
            st->stroke = st->color;
        }
        return;
    }
    b32 is_none = 0;
    Color col = rgba(0, 0, 0, RGBA_MAX);
    if (vis_parse_css_color(val, &col, &is_none)) {
        if (is_fill) {
            st->has_fill = !is_none;
            st->fill_grad = svg_grad_h_nil();
            st->fill_cur_col = 0;
            st->fill = col;
        } else {
            st->has_stroke = !is_none;
            st->stroke_grad = svg_grad_h_nil();
            st->stroke_cur_col = 0;
            st->stroke = col;
        }
    }
}

static void svg_apply_decls(SvgParser *p, SvgStyle *st, Str decls, b32 is_svg, b32 *io_disp_none);

static void svg_apply_attr(SvgParser *p, SvgStyle *st, Str name, Str val,
                           b32 allow_style, b32 is_svg, b32 *io_disp_none) {
    val = svg_strip_important(val);
    if (val.len <= 0) return;
    if (str_eq_nocase(name, STR("fill"))) {
        svg_apply_paint(p, st, 1, val);
    } else if (str_eq_nocase(name, STR("stroke"))) {
        svg_apply_paint(p, st, 0, val);
    } else if (str_eq_nocase(name, STR("color"))) {
        b32 is_none = 0;
        Color col = rgba(0, 0, 0, RGBA_MAX);
        if (vis_parse_css_color(val, &col, &is_none) && !is_none) st->color = col;
    } else if (str_eq_nocase(name, STR("fill-rule"))) {
        if (str_eq_nocase(val, STR("evenodd"))) st->fill_rule = SVG_FILL_EVENODD;
        else if (str_eq_nocase(val, STR("nonzero"))) st->fill_rule = SVG_FILL_NONZERO;
    } else if (str_eq_nocase(name, STR("display"))) {
        if (io_disp_none) *io_disp_none = str_eq_nocase(val, STR("none")) ? 1 : 0;
    } else if (str_eq_nocase(name, STR("visibility"))) {
        if (str_eq_nocase(val, STR("hidden")) || str_eq_nocase(val, STR("collapse"))) st->hidden = 1;
        else if (str_eq_nocase(val, STR("visible"))) st->hidden = 0;
    } else if (str_eq_nocase(name, STR("stroke-width"))) {
        st->stroke_w = f32_max(0.0f, svg_parse_len(val, st->stroke_w));
    } else if (str_eq_nocase(name, STR("opacity"))) {
        st->opacity *= f32_clamp(0.0f, svg_parse_len(val, 1.0f), 1.0f);
    } else if (str_eq_nocase(name, STR("fill-opacity"))) {
        st->fill_op = f32_clamp(0.0f, svg_parse_len(val, 1.0f), 1.0f);
    } else if (str_eq_nocase(name, STR("stroke-opacity"))) {
        st->stroke_op = f32_clamp(0.0f, svg_parse_len(val, 1.0f), 1.0f);
    } else if (str_eq_nocase(name, STR("font-size"))) {
        st->font_size = f32_max(SVG_FONT_USER_MIN,
                                svg_parse_len_font(val, st->font_size, st->font_size, st->font_size, 0));
    } else if (str_eq_nocase(name, STR("font-weight"))) {
        svg_apply_font_weight(st, val);
    } else if (str_eq_nocase(name, STR("font-style"))) {
        if (str_eq_nocase(val, STR("italic")) || str_starts_with_nocase(val, STR("oblique"))) {
            st->font_flags |= SVG_FONT_FLAG_ITALIC;
        } else if (str_eq_nocase(val, STR("normal"))) {
            st->font_flags &= (u8)~SVG_FONT_FLAG_ITALIC;
        }
    } else if (str_eq_nocase(name, STR("font-family"))) {
        if (svg_is_mono_family(val)) st->font_flags |= SVG_FONT_FLAG_MONO;
        else st->font_flags &= (u8)~SVG_FONT_FLAG_MONO;
    } else if (str_eq_nocase(name, STR("font"))) {
        svg_apply_font_shorthand(st, val);
    } else if (str_eq_nocase(name, STR("text-anchor"))) {
        st->text_anchor = str_eq_nocase(val, STR("middle")) ? SVG_TEXT_ANCH_MID
                        : (str_eq_nocase(val, STR("end")) ? SVG_TEXT_ANCH_END : SVG_TEXT_ANCH_START);
    } else if (str_eq_nocase(name, STR("dominant-baseline")) ||
               str_eq_nocase(name, STR("alignment-baseline"))) {
        if (str_eq_nocase(val, STR("middle")) || str_eq_nocase(val, STR("central")) ||
            str_eq_nocase(val, STR("mathematical"))) {
            st->text_baseline = SVG_TEXT_BASE_MID;
        } else if (str_eq_nocase(val, STR("hanging")) || str_eq_nocase(val, STR("text-before-edge")) ||
                   str_eq_nocase(val, STR("before-edge")) || str_eq_nocase(val, STR("text-top"))) {
            st->text_baseline = SVG_TEXT_BASE_HANG;
        } else if (str_eq_nocase(val, STR("ideographic")) || str_eq_nocase(val, STR("text-after-edge")) ||
                   str_eq_nocase(val, STR("after-edge")) || str_eq_nocase(val, STR("text-bottom"))) {
            st->text_baseline = SVG_TEXT_BASE_AFTER;
        } else {
            st->text_baseline = SVG_TEXT_BASE_AUTO;
        }
    } else if (str_eq_nocase(name, STR("transform"))) {
        svg_apply_transform(st, val);
    } else if (is_svg && p && (str_eq_nocase(name, STR("background")) ||
                               str_eq_nocase(name, STR("background-color")) ||
                               str_eq_nocase(name, STR("viewport-fill")))) {
        b32 is_none = 0;
        Color bg = rgba(0, 0, 0, 0);
        b32 ok = vis_parse_css_color(val, &bg, &is_none);
        if (!ok) {
            isize sp = 0;
            while (sp < val.len && !ascii_is_space(val.data[sp])) sp++;
            ok = vis_parse_css_color(str_slice(val, 0, sp), &bg, &is_none);
        }
        if (ok && !is_none && bg.a > 0) {
            p->has_doc_bg = 1;
            p->doc_bg_rgb = ((u32)bg.r << SVG_RGB_SHIFT_R) | ((u32)bg.g << SVG_RGB_SHIFT_G) | (u32)bg.b;
        }
    } else if (allow_style && str_eq_nocase(name, STR("style"))) {
        svg_apply_decls(p, st, val, is_svg, io_disp_none);
    }
}

static isize svg_skip_css_ws(Str s, isize pos) {
    while (pos < s.len) {
        if (ascii_is_space(s.data[pos])) {
            pos++;
        } else if (pos + 1 < s.len && s.data[pos] == '/' && s.data[pos + 1] == '*') {
            pos += 2;
            while (pos + 1 < s.len && !(s.data[pos] == '*' && s.data[pos + 1] == '/')) pos++;
            if (pos + 1 < s.len) pos += 2;
        } else {
            break;
        }
    }
    return pos;
}

static void svg_apply_decls(SvgParser *p, SvgStyle *st, Str decls, b32 is_svg, b32 *io_disp_none) {
    isize pos = 0;
    for (i32 n = 0; pos < decls.len && n < SVG_MAX_STYLE_PROPS; ++n) {
        pos = svg_skip_css_ws(decls, pos);
        if (pos >= decls.len) break;
        isize ds = pos;
        while (pos < decls.len && decls.data[pos] != ';') pos++;
        Str item = str_trim(str_slice(decls, ds, pos));
        if (pos < decls.len && decls.data[pos] == ';') pos++;
        Cut kv = str_cut(item, ':');
        if (kv.ok) svg_apply_attr(p, st, str_trim(kv.head), str_trim(kv.tail), 0, is_svg, io_disp_none);
    }
}

static void svg_parse_css_rules(SvgParser *p, Str css) {
    isize pos = 0;
    while (pos < css.len && p->rule_count < SVG_MAX_CSS_RULES) {
        pos = svg_skip_css_ws(css, pos);
        if (pos >= css.len) break;
        isize sel_s = pos;
        while (pos < css.len && css.data[pos] != '{') pos++;
        if (pos >= css.len) break;
        Str sels = str_trim(str_slice(css, sel_s, pos));
        pos++;
        isize body_s = pos;
        i32 brace = 1;
        while (pos < css.len && brace > 0) {
            if (css.data[pos] == '{') brace++;
            else if (css.data[pos] == '}') brace--;
            pos++;
        }
        Str decls = str_trim(str_slice(css, body_s, (brace == 0) ? (pos - 1) : pos));
        if (sels.len <= 0 || decls.len <= 0 || sels.data[0] == '@') continue;

        Str rem = sels;
        while (rem.len > 0 && p->rule_count < SVG_MAX_CSS_RULES) {
            Cut c = str_cut(rem, ',');
            rem = c.ok ? c.tail : STR_EMPTY;
            Str s = str_trim(c.head);
            if (s.len <= 0 || str_find(s, STR(":")) >= 0 || str_find(s, STR(" ")) >= 0) continue;
            SvgCssRule r = { 0 };
            r.decls = decls;
            if (s.data[0] == '.' && s.len > 1) {
                r.kind = SVG_CSS_CLASS;
                r.sel = str_slice(s, 1, s.len);
            } else if (s.data[0] == '#' && s.len > 1) {
                r.kind = SVG_CSS_ID;
                r.sel = str_slice(s, 1, s.len);
            } else {
                Cut tc = str_cut(s, '.');
                if (tc.ok && tc.head.len > 0 && tc.tail.len > 0) {
                    r.kind = SVG_CSS_CLASS;
                    r.tag_sel = tc.head;
                    r.sel = tc.tail;
                } else {
                    r.kind = SVG_CSS_TAG;
                    r.sel = s;
                }
            }
            p->rules[p->rule_count++] = r;
        }
    }
}

static b32 svg_class_list_has(Str class_list, Str cls) {
    isize pos = 0;
    while (pos < class_list.len) {
        while (pos < class_list.len && ascii_is_space(class_list.data[pos])) pos++;
        isize s = pos;
        while (pos < class_list.len && !ascii_is_space(class_list.data[pos])) pos++;
        if (pos > s && str_eq(str_slice(class_list, s, pos), cls)) return 1;
    }
    return 0;
}

static void svg_apply_css_rules(SvgParser *p, SvgStyle *st, Str tag, Str attr_cls, Str attr_id,
                                b32 is_svg, b32 *io_disp_none) {
    if (p->rule_count <= 0) return;
    for (u8 pass = SVG_CSS_TAG; pass <= SVG_CSS_ID; ++pass) {
        for (i32 i = 0; i < p->rule_count; ++i) {
            const SvgCssRule *r = &p->rules[i];
            if (r->kind != pass) continue;
            b32 hit = 0;
            if (pass == SVG_CSS_TAG) {
                hit = str_eq_nocase(tag, r->sel);
            } else if (pass == SVG_CSS_CLASS) {
                hit = (attr_cls.len > 0) &&
                      (r->tag_sel.len == 0 || str_eq_nocase(tag, r->tag_sel)) &&
                      svg_class_list_has(attr_cls, r->sel);
            } else {
                hit = (attr_id.len > 0) && str_eq(attr_id, r->sel);
            }
            if (hit) svg_apply_decls(p, st, r->decls, is_svg, io_disp_none);
        }
    }
}

/* ---- Shape, Polygon, Bezier & Path Flattening ---- */

static void svg_finish_shape(SvgParser *p, const SvgStyle *st, i32 seg_start, b32 allow_fill, b32 is_root_rect) {
    i32 cnt = p->seg_count - seg_start;
    if (cnt <= 0 || st->hidden) {
        p->seg_count = seg_start;
        return;
    }
    if (p->shape_count >= SVG_MAX_SHAPES) {
        p->was_capped = 1;
        p->seg_count = seg_start;
        return;
    }
    SvgShape *sh = &p->shapes[p->shape_count];
    if (p->shape_count == 0 && is_root_rect) p->first_is_root_rect = 1;
    p->shape_count++;
    sh->seg_start = (u16)seg_start;
    sh->seg_count = (u16)cnt;
    b32 has_fill = (allow_fill && st->has_fill) ? 1 : 0;
    b32 has_stroke = (st->has_stroke && st->stroke_w > 0.0f) ? 1 : 0;
    sh->flags = (u8)((has_fill ? SVG_SHAPE_F_HAS_FILL : 0u) |
                     (has_stroke ? SVG_SHAPE_F_HAS_STROKE : 0u) |
                     ((st->fill_rule == SVG_FILL_EVENODD) ? SVG_SHAPE_F_EVENODD : 0u));
    sh->fill_grad = has_fill ? st->fill_grad : svg_grad_h_nil();
    f32 fa = f32_clamp(0.0f, st->opacity * st->fill_op, 1.0f);
    f32 sa = f32_clamp(0.0f, st->opacity * st->stroke_op, 1.0f);
    Color fc = st->fill_cur_col ? st->color : st->fill;
    Color sc = st->stroke_cur_col ? st->color : st->stroke;
    u8 fill_a = svg_grad_h_is_valid(sh->fill_grad)
                    ? (u8)(fa * VIS_RGBA_MAX_F + VIS_ROUND_HALF)
                    : (u8)((f32)fc.a * fa + VIS_ROUND_HALF);
    sh->fill = rgba(fc.r, fc.g, fc.b, fill_a);
    sh->stroke = rgba(sc.r, sc.g, sc.b, (u8)((f32)sc.a * sa + VIS_ROUND_HALF));
    sh->stroke_w = st->stroke_w * svg_mat_scale_est(st->mat);

    f32 bx0 = p->segs[seg_start].x0;
    f32 bx1 = bx0;
    f32 by0 = p->segs[seg_start].y0;
    f32 by1 = by0;
    for (i32 i = seg_start; i < seg_start + cnt; ++i) {
        bx0 = f32_min(bx0, f32_min(p->segs[i].x0, p->segs[i].x1));
        bx1 = f32_max(bx1, f32_max(p->segs[i].x0, p->segs[i].x1));
        by0 = f32_min(by0, f32_min(p->segs[i].y0, p->segs[i].y1));
        by1 = f32_max(by1, f32_max(p->segs[i].y0, p->segs[i].y1));
    }
    sh->bx0 = bx0;
    sh->by0 = by0;
    sh->bx1 = bx1;
    sh->by1 = by1;
}

static inline void svg_pseg(SvgParser *p, SvgMat m, f32 x0, f32 y0, f32 x1, f32 y1, u8 kind) {
    vis_push_seg(p->segs, &p->seg_count, SVG_MAX_PATH_SEGS, &p->was_capped, m, x0, y0, x1, y1, kind);
}

static void svg_emit_poly(SvgParser *p, const SvgStyle *st, Str pts, b32 closed) {
    i32 s0 = p->seg_count;
    isize pos = 0;
    f32 fx = 0.0f;
    f32 fy = 0.0f;
    f32 px = 0.0f;
    f32 py = 0.0f;
    i32 cnt = 0;
    while (pos < pts.len) {
        f32 x = 0.0f;
        f32 y = 0.0f;
        if (!vis_parse_num_token(pts, &pos, &x) || !vis_parse_num_token(pts, &pos, &y)) break;
        if (cnt == 0) {
            fx = x;
            fy = y;
        } else {
            svg_pseg(p, st->mat, px, py, x, y, SVG_SEG_NORMAL);
        }
        px = x;
        py = y;
        cnt++;
    }
    if (cnt >= SVG_HEX_SHORT_RGB) {
        svg_pseg(p, st->mat, px, py, fx, fy, closed ? SVG_SEG_CLOSE_BOTH : SVG_SEG_CLOSE_FILL);
    }
    svg_finish_shape(p, st, s0, closed || st->has_fill, 0);
}

enum {
    SVG_BEZ_MIN_STEPS   = 16,
    SVG_BEZ_MAX_STEPS   = 64,
    SVG_BEZ_BUDGET_HALF = SVG_MAX_PATH_SEGS / 2,
};

static const f32 SVG_BEZ_WANG_CUBIC = 0.75f;
static const f32 SVG_BEZ_WANG_QUAD  = 0.25f;
static const f32 SVG_BEZ_FLAT_TOL   = 0.08f;

static i32 svg_bezier_steps(const SvgParser *p, SvgMat m, b32 is_cubic,
                            f32 x0, f32 y0, f32 x1, f32 y1, f32 x2, f32 y2, f32 x3, f32 y3) {
    if (p && p->seg_count >= SVG_BEZ_BUDGET_HALF) return SVG_BEZIER_STEPS;
    f32 p0x = 0.0f, p0y = 0.0f, p1x = 0.0f, p1y = 0.0f;
    f32 p2x = 0.0f, p2y = 0.0f, p3x = 0.0f, p3y = 0.0f;
    svg_mat_pt(m, x0, y0, &p0x, &p0y);
    svg_mat_pt(m, x1, y1, &p1x, &p1y);
    svg_mat_pt(m, x2, y2, &p2x, &p2y);
    f32 ax = p0x - VIS_TWO * p1x + p2x;
    f32 ay = p0y - VIS_TWO * p1y + p2y;
    f32 dd = draw_f32_sqrt(ax * ax + ay * ay);
    if (is_cubic) {
        svg_mat_pt(m, x3, y3, &p3x, &p3y);
        f32 bx = p1x - VIS_TWO * p2x + p3x;
        f32 by = p1y - VIS_TWO * p2y + p3y;
        f32 db = draw_f32_sqrt(bx * bx + by * by);
        if (db > dd) dd = db;
    }
    f32 k = is_cubic ? SVG_BEZ_WANG_CUBIC : SVG_BEZ_WANG_QUAD;
    f32 est = draw_f32_sqrt(k * dd / SVG_BEZ_FLAT_TOL);
    i32 steps = (est == est) ? (i32)f32_ceil(est) : SVG_BEZ_MIN_STEPS;
    return i32_clamp(SVG_BEZ_MIN_STEPS, steps, SVG_BEZ_MAX_STEPS);
}

static void svg_emit_bezier(SvgParser *p, SvgMat m, b32 is_cubic,
                            f32 x0, f32 y0, f32 x1, f32 y1, f32 x2, f32 y2, f32 x3, f32 y3) {
    i32 steps = svg_bezier_steps(p, m, is_cubic, x0, y0, x1, y1, x2, y2, x3, y3);
    f32 px = x0;
    f32 py = y0;
    for (i32 i = 1; i <= steps; ++i) {
        f32 t = (f32)i / (f32)steps;
        f32 u = 1.0f - t;
        f32 nx = is_cubic
                     ? (u * u * u * x0 + VIS_CUBIC_THREE * u * u * t * x1 +
                        VIS_CUBIC_THREE * u * t * t * x2 + t * t * t * x3)
                     : (u * u * x0 + VIS_TWO * u * t * x1 + t * t * x2);
        f32 ny = is_cubic
                     ? (u * u * u * y0 + VIS_CUBIC_THREE * u * u * t * y1 +
                        VIS_CUBIC_THREE * u * t * t * y2 + t * t * t * y3)
                     : (u * u * y0 + VIS_TWO * u * t * y1 + t * t * y2);
        svg_pseg(p, m, px, py, nx, ny, SVG_SEG_NORMAL);
        px = nx;
        py = ny;
    }
}

static b32 svg_read_nums(Str d, isize *pos, f32 *out, i32 count) {
    for (i32 i = 0; i < count; ++i) {
        if (!vis_parse_num_token(d, pos, &out[i])) return 0;
    }
    return 1;
}

static void svg_emit_path(SvgParser *p, const SvgStyle *st, Str d) {
    i32 s0 = p->seg_count;
    isize pos = 0;
    u8 cmd = 0;
    f32 cx = 0.0f;
    f32 cy = 0.0f;
    f32 sx = 0.0f;
    f32 sy = 0.0f;
    f32 ctrl_x = 0.0f;
    f32 ctrl_y = 0.0f;
    b32 has_sub = 0;
    b32 prev_c = 0;
    b32 prev_q = 0;

    while (pos < d.len && p->seg_count < SVG_MAX_PATH_SEGS) {
        while (pos < d.len && (ascii_is_space(d.data[pos]) || d.data[pos] == ',')) pos++;
        if (pos >= d.len) break;
        if (ascii_is_alpha(d.data[pos])) cmd = d.data[pos++];
        else if (cmd == 0) break;

        b32 rel = (cmd >= 'a' && cmd <= 'z');
        u8 uc = ascii_upper(cmd);
        if (uc == 'Z') {
            if (has_sub && (f32_abs(cx - sx) > VIS_EPS || f32_abs(cy - sy) > VIS_EPS)) {
                svg_pseg(p, st->mat, cx, cy, sx, sy, SVG_SEG_CLOSE_BOTH);
            }
            cx = sx;
            cy = sy;
            has_sub = 0;
            prev_c = 0;
            prev_q = 0;
            cmd = 0;
            continue;
        }
        if (uc != 'M' && !has_sub) {
            sx = cx;
            sy = cy;
            has_sub = 1;
        }
        f32 v[SVG_ARC_ARGS_N];
        if (uc == 'M' || uc == 'L' || uc == 'T') {
            if (!svg_read_nums(d, &pos, v, 2)) break;
            if (rel) {
                v[0] += cx;
                v[1] += cy;
            }
            if (uc == 'M') {
                if (has_sub && (f32_abs(cx - sx) > VIS_EPS || f32_abs(cy - sy) > VIS_EPS)) {
                    svg_pseg(p, st->mat, cx, cy, sx, sy, SVG_SEG_CLOSE_FILL);
                }
                sx = v[0];
                sy = v[1];
                has_sub = 1;
                cmd = rel ? (u8)'l' : (u8)'L';
                prev_c = 0;
                prev_q = 0;
            } else if (uc == 'L') {
                svg_pseg(p, st->mat, cx, cy, v[0], v[1], SVG_SEG_NORMAL);
                prev_c = 0;
                prev_q = 0;
            } else {
                f32 qx = prev_q ? (VIS_TWO * cx - ctrl_x) : cx;
                f32 qy = prev_q ? (VIS_TWO * cy - ctrl_y) : cy;
                svg_emit_bezier(p, st->mat, 0, cx, cy, qx, qy, v[0], v[1], 0.0f, 0.0f);
                ctrl_x = qx;
                ctrl_y = qy;
                prev_q = 1;
                prev_c = 0;
            }
            cx = v[0];
            cy = v[1];
        } else if (uc == 'H' || uc == 'V') {
            if (!svg_read_nums(d, &pos, v, 1)) break;
            f32 nx = (uc == 'H') ? (rel ? cx + v[0] : v[0]) : cx;
            f32 ny = (uc == 'V') ? (rel ? cy + v[0] : v[0]) : cy;
            svg_pseg(p, st->mat, cx, cy, nx, ny, SVG_SEG_NORMAL);
            cx = nx;
            cy = ny;
            prev_c = 0;
            prev_q = 0;
        } else if (uc == 'C') {
            if (!svg_read_nums(d, &pos, v, SVG_MAT_ARGS_MAX)) break;
            if (rel) {
                for (i32 i = 0; i < SVG_MAT_ARGS_MAX; i += 2) {
                    v[i] += cx;
                    v[i + 1] += cy;
                }
            }
            svg_emit_bezier(p, st->mat, 1, cx, cy, v[0], v[1], v[2], v[SVG_HEX_SHORT_RGB],
                            v[SVG_MAT_E_IDX], v[SVG_MAT_F_IDX]);
            ctrl_x = v[2];
            ctrl_y = v[SVG_HEX_SHORT_RGB];
            cx = v[SVG_MAT_E_IDX];
            cy = v[SVG_MAT_F_IDX];
            prev_c = 1;
            prev_q = 0;
        } else if (uc == 'S' || uc == 'Q') {
            if (!svg_read_nums(d, &pos, v, SVG_RGB_ARGS_MAX)) break;
            if (rel) {
                v[0] += cx;
                v[1] += cy;
                v[2] += cx;
                v[SVG_HEX_SHORT_RGB] += cy;
            }
            if (uc == 'S') {
                f32 c1x = prev_c ? (VIS_TWO * cx - ctrl_x) : cx;
                f32 c1y = prev_c ? (VIS_TWO * cy - ctrl_y) : cy;
                svg_emit_bezier(p, st->mat, 1, cx, cy, c1x, c1y, v[0], v[1], v[2], v[SVG_HEX_SHORT_RGB]);
                prev_c = 1;
                prev_q = 0;
            } else {
                svg_emit_bezier(p, st->mat, 0, cx, cy, v[0], v[1], v[2], v[SVG_HEX_SHORT_RGB], 0.0f, 0.0f);
                prev_q = 1;
                prev_c = 0;
            }
            ctrl_x = v[0];
            ctrl_y = v[1];
            cx = v[2];
            cy = v[SVG_HEX_SHORT_RGB];
        } else if (uc == 'A') {
            b32 fa = 0;
            b32 fs = 0;
            f32 end_pt[2] = { 0.0f, 0.0f };
            if (!svg_read_nums(d, &pos, v, SVG_HEX_SHORT_RGB) ||
                !vis_parse_arc_flag(d, &pos, &fa) ||
                !vis_parse_arc_flag(d, &pos, &fs) ||
                !svg_read_nums(d, &pos, end_pt, 2)) {
                break;
            }
            f32 ex = rel ? (cx + end_pt[0]) : end_pt[0];
            f32 ey = rel ? (cy + end_pt[1]) : end_pt[1];
            vis_emit_arc_segs(p->segs, &p->seg_count, SVG_MAX_PATH_SEGS, &p->was_capped,
                              st->mat, cx, cy, v[0], v[1], v[2], fa, fs, ex, ey);
            cx = ex;
            cy = ey;
            prev_c = 0;
            prev_q = 0;
        } else {
            break;
        }
    }
    if (has_sub && (f32_abs(cx - sx) > VIS_EPS || f32_abs(cy - sy) > VIS_EPS)) {
        svg_pseg(p, st->mat, cx, cy, sx, sy, SVG_SEG_CLOSE_FILL);
    }
    svg_finish_shape(p, st, s0, 1, 0);
}

/* ---- SVG <text> / <tspan> Layout, Whitespace Collapsing & Chunk Alignment ---- */

static f32 svg_measure_text_user(OS_FontStyle fstyle, f32 font_size, Str txt) {
    if (txt.len <= 0 || font_size <= 0.0f) return 0.0f;
    i32 ref_w = os_text_width(fstyle, SVG_FONT_MEAS_PX, txt);
    return (f32)ref_w * (font_size / (f32)SVG_FONT_MEAS_PX);
}

static Str svg_collapse_ws(Arena *a, Str raw, b32 *out_lead_ws, b32 *out_trail_ws) {
    *out_lead_ws = 0;
    *out_trail_ws = 0;
    if (raw.len <= 0) return STR_EMPTY;
    isize s = 0;
    while (s < raw.len && ascii_is_space(raw.data[s])) s++;
    if (s > 0) *out_lead_ws = 1;
    if (s >= raw.len) {
        *out_trail_ws = 1;
        return STR_EMPTY;
    }
    isize e = raw.len;
    while (e > s && ascii_is_space(raw.data[e - 1])) e--;
    if (e < raw.len) *out_trail_ws = 1;
    u8 *buf = arena_push_raw(a, u8, e - s);
    isize out_n = 0;
    b32 in_ws = 0;
    for (isize i = s; i < e; ++i) {
        u8 ch = raw.data[i];
        if (ascii_is_space(ch)) {
            if (!in_ws) {
                buf[out_n++] = ' ';
                in_ws = 1;
            }
        } else {
            buf[out_n++] = ch;
            in_ws = 0;
        }
    }
    return str_make(buf, out_n);
}

static void svg_text_begin_chunk(SvgParser *p, const SvgStyle *st) {
    p->txt.chunk_start = p->text_count;
    p->txt.chunk_anchor = st->text_anchor;
    p->txt.chunk_x0 = p->txt.cur_x;
    p->txt.chunk_mat = st->mat;
    p->txt.chunk_has_text = 0;
    p->txt.pending_space_w = 0.0f;
}

static void svg_text_finalize_chunk(SvgParser *p) {
    i32 s0 = p->txt.chunk_start;
    i32 cnt = p->text_count - s0;
    if (cnt == 1) {
        p->texts[s0].anchor = p->txt.chunk_anchor;
    } else if (cnt > 1) {
        if (p->txt.chunk_anchor == SVG_TEXT_ANCH_MID || p->txt.chunk_anchor == SVG_TEXT_ANCH_END) {
            f32 total_w = f32_max(0.0f, p->txt.cur_x - p->txt.chunk_x0);
            f32 shift = (p->txt.chunk_anchor == SVG_TEXT_ANCH_MID) ? (-total_w * VIS_ROUND_HALF) : (-total_w);
            f32 dxw = p->txt.chunk_mat.a * shift;
            f32 dyw = p->txt.chunk_mat.b * shift;
            for (i32 i = s0; i < p->text_count; ++i) {
                p->texts[i].x += dxw;
                p->texts[i].y += dyw;
                p->texts[i].anchor = SVG_TEXT_ANCH_START;
            }
        } else {
            for (i32 i = s0; i < p->text_count; ++i) {
                p->texts[i].anchor = SVG_TEXT_ANCH_START;
            }
        }
    }
    p->txt.chunk_start = p->text_count;
    p->txt.chunk_has_text = 0;
    p->txt.pending_space_w = 0.0f;
}

static void svg_text_enter(SvgParser *p, const SvgStyle *st, b32 is_tspan, b32 is_open,
                           Str ax_s, Str ay_s, Str adx_s, Str ady_s, f32 ref_w, f32 ref_h) {
    if (!is_tspan) {
        if (!is_open || p->depth + 1 >= SVG_MAX_DEPTH) return;
        svg_text_finalize_chunk(p);
        p->txt.depth++;
        p->txt.cur_x = (ax_s.len > 0) ? svg_parse_text_len(ax_s, 0.0f, st->font_size, ref_w) : 0.0f;
        p->txt.cur_y = (ay_s.len > 0) ? svg_parse_text_len(ay_s, 0.0f, st->font_size, ref_h) : 0.0f;
        if (adx_s.len > 0) p->txt.cur_x += svg_parse_text_len(adx_s, 0.0f, st->font_size, ref_w);
        if (ady_s.len > 0) p->txt.cur_y += svg_parse_text_len(ady_s, 0.0f, st->font_size, ref_h);
        svg_text_begin_chunk(p, st);
        return;
    }
    if (p->txt.depth <= 0) return;
    b32 has_abs = (ax_s.len > 0 || ay_s.len > 0) ? 1 : 0;
    if (has_abs) {
        svg_text_finalize_chunk(p);
        if (ax_s.len > 0) p->txt.cur_x = svg_parse_text_len(ax_s, p->txt.cur_x, st->font_size, ref_w);
        if (ay_s.len > 0) p->txt.cur_y = svg_parse_text_len(ay_s, p->txt.cur_y, st->font_size, ref_h);
    }
    if (adx_s.len > 0) p->txt.cur_x += svg_parse_text_len(adx_s, 0.0f, st->font_size, ref_w);
    if (ady_s.len > 0) p->txt.cur_y += svg_parse_text_len(ady_s, 0.0f, st->font_size, ref_h);
    if (has_abs) svg_text_begin_chunk(p, st);
}

static void svg_text_emit_node(SvgParser *p, const SvgStyle *st, Str raw) {
    if (!p || !st || raw.len <= 0) return;
    b32 lead_ws = 0;
    b32 trail_ws = 0;
    Str txt = svg_collapse_ws(p->arena, raw, &lead_ws, &trail_ws);
    OS_FontStyle fstyle = svg_resolve_font_style(st->font_flags);
    f32 sp_w = (trail_ws || lead_ws) ? svg_measure_text_user(fstyle, st->font_size, STR(" ")) : 0.0f;
    if (txt.len <= 0) {
        if (p->txt.chunk_has_text && sp_w > p->txt.pending_space_w) p->txt.pending_space_w = sp_w;
        return;
    }
    if (p->txt.chunk_has_text) {
        f32 gap = (p->txt.pending_space_w > 0.0f) ? p->txt.pending_space_w : (lead_ws ? sp_w : 0.0f);
        p->txt.cur_x += gap;
    } else {
        p->txt.chunk_x0 = p->txt.cur_x;
        p->txt.chunk_anchor = st->text_anchor;
        p->txt.chunk_mat = st->mat;
    }
    p->txt.pending_space_w = trail_ws ? sp_w : 0.0f;
    p->txt.chunk_has_text = 1;

    f32 adv = svg_measure_text_user(fstyle, st->font_size, txt);
    f32 fa = f32_clamp(0.0f, st->opacity * st->fill_op, 1.0f);
    Color fc = st->fill_cur_col ? st->color : (st->has_fill ? st->fill : rgba(0, 0, 0, 0));
    u8 alpha = (u8)((f32)fc.a * fa + VIS_ROUND_HALF);
    if (!st->hidden && alpha > 0u) {
        if (p->text_count < SVG_MAX_TEXTS) {
            SvgTextItem *ti = &p->texts[p->text_count++];
            svg_mat_pt(st->mat, p->txt.cur_x, p->txt.cur_y, &ti->x, &ti->y);
            ti->font_size = st->font_size * svg_mat_scale_est(st->mat);
            ti->anchor = st->text_anchor;
            ti->baseline = st->text_baseline;
            ti->font_style = (u8)fstyle;
            ti->col = rgba(fc.r, fc.g, fc.b, alpha);
            ti->text = txt;
        } else {
            p->was_capped = 1;
        }
    }
    p->txt.cur_x += adv;
}

