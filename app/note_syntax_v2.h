#pragma once

/*
 * app/note_syntax_v2.h — Wave 17 Syntax Highlighters, Extension Tables & Comment Prefixes.
 * Supports: XML/XAML/csproj/SVG, Makefile, GDScript, Godot Scene (.tscn/.tres),
 * Log (timestamps/severities/logfmt/tags), Graphviz DOT, and Wavefront OBJ/MTL.
 * Included by app/note_syntax.c after app/note_syntax_langs.h.
 * Pure C11, zero libc, zero recursion, Power-of-Ten bounded loops, small stack footprint.
 */

enum {
    SYN_V2_CDATA_OPEN_LEN = 9,
    SYN_V2_CDATA_END_LEN  = 3,
    SYN_V2_XML_CMT_LEN    = 4,
    SYN_V2_XML_ENT_MAX    = 16,
    SYN_V2_LOG_TAG_MAX    = 48,
    SYN_V2_LOG_UUID_LEN   = 36,
    SYN_V2_LOG_U_G1       = 8,
    SYN_V2_LOG_U_G2       = 13,
    SYN_V2_LOG_U_G3       = 18,
    SYN_V2_LOG_U_G4       = 23,
    SYN_V2_LOG_IPV4_PARTS = 4,
    SYN_V2_LOG_OCTET_MAX  = 3,
    SYN_V2_LOG_CLF_MIN    = 20,
    SYN_V2_LOG_MON_LEN    = 3,
    SYN_V2_LOG_YEAR_LEN   = 4,
    SYN_V2_LOG_TZ_LEN     = 5,
    SYN_V2_LOG_PORT_MAX   = 5,
    SYN_V2_LOG_SVC_MAX    = 40,
    SYN_V2_LOG_UNIT_MAX   = 4,
    SYN_V2_PRI_MAX_DIG    = 3,
    SYN_V2_MAKE_DEPTH_MAX = 16,
};

#define SYN_V2_WLIST(arr) { (arr), (i32)countof(arr) }

/* ---- Extension, Basename & Tag Tables ---- */

static const SynExtEntry kSynV2ExtTable[] = {
    { "xml", SYN_LANG_XML }, { "xaml", SYN_LANG_XML }, { "csproj", SYN_LANG_XML },
    { "vbproj", SYN_LANG_XML }, { "fsproj", SYN_LANG_XML }, { "props", SYN_LANG_XML },
    { "targets", SYN_LANG_XML }, { "svg", SYN_LANG_XML }, { "plist", SYN_LANG_XML },
    { "xhtml", SYN_LANG_XML }, { "resx", SYN_LANG_XML }, { "config", SYN_LANG_XML },
    { "mk", SYN_LANG_MAKEFILE }, { "mak", SYN_LANG_MAKEFILE },
    { "gd", SYN_LANG_GDSCRIPT },
    { "tscn", SYN_LANG_TSCN }, { "tres", SYN_LANG_TSCN },
    { "godot", SYN_LANG_TSCN }, { "import", SYN_LANG_TSCN },
    { "log", SYN_LANG_LOG },
    { "dot", SYN_LANG_DOT }, { "gv", SYN_LANG_DOT },
    { "obj", SYN_LANG_OBJ }, { "mtl", SYN_LANG_OBJ },
    { "stl", SYN_LANG_OBJ }, { "ply", SYN_LANG_OBJ },
    { "glb", SYN_LANG_OBJ }, { "gltf", SYN_LANG_JSON },
};

static const SynExtEntry kSynV2FileNames[] = {
    { "Makefile", SYN_LANG_MAKEFILE },
    { "makefile", SYN_LANG_MAKEFILE },
    { "GNUmakefile", SYN_LANG_MAKEFILE },
};

static const SynExtEntry kSynV2TagAliases[] = {
    { "makefile", SYN_LANG_MAKEFILE }, { "make", SYN_LANG_MAKEFILE },
    { "gnumakefile", SYN_LANG_MAKEFILE }, { "gdscript", SYN_LANG_GDSCRIPT },
    { "godot-scene", SYN_LANG_TSCN }, { "godot_scene", SYN_LANG_TSCN },
    { "logs", SYN_LANG_LOG }, { "graphviz", SYN_LANG_DOT },
    { "wavefront", SYN_LANG_OBJ },
};

/* ---- Strictly ASCII-Sorted Keyword & Type Tables ---- */

static const char *const kKwGd[] = {
    "and", "as", "assert", "await", "break", "breakpoint", "class", "class_name", "const",
    "continue", "elif", "else", "enum", "extends", "false", "for", "func", "if", "in", "is",
    "load", "match", "not", "null", "or", "pass", "preload", "return", "self", "signal",
    "static", "super", "true", "var", "while", "yield",
};

static const char *const kTyGd[] = {
    "Array", "Basis", "Callable", "Color", "Control", "Dictionary", "Node", "Node2D", "Node3D",
    "NodePath", "Object", "PackedScene", "Quaternion", "Rect2", "Resource", "Signal", "String",
    "StringName", "Transform2D", "Transform3D", "Variant", "Vector2", "Vector2i", "Vector3",
    "Vector3i", "Vector4", "bool", "float", "int", "void",
};

static const SynLangSpec kSynSpecGd = {
    "GDScript",
    SYNF_CMT_HASH | SYNF_STR_DOUBLE | SYNF_STR_SINGLE | SYNF_STR_TRIPLE |
    SYNF_PREPROC_AT | SYNF_FUNC_CALL | SYNF_STR_PREFIX,
    SYN_V2_WLIST(kKwGd),
    SYN_V2_WLIST(kTyGd),
};

static const char *const kKwMakeDir[] = {
    "define", "else", "endef", "endif", "export", "ifdef", "ifeq", "ifndef", "ifneq",
    "include", "override", "private", "sinclude", "undefine", "unexport", "vpath",
};

static const char *const kKwDot[] = {
    "digraph", "edge", "graph", "node", "strict", "subgraph",
};

static const char *const kTyDot[] = {
    "color", "dir", "fillcolor", "fontcolor", "fontname", "fontsize", "headlabel", "height",
    "label", "penwidth", "rank", "rankdir", "shape", "splines", "style", "taillabel",
    "weight", "width",
};

static const char *const kKwObj[] = {
    "Ka", "Kd", "Ke", "Ks", "Ni", "Ns", "Tf", "Tr",
    "bump", "comment", "d", "decal", "disp", "element", "end_header",
    "endfacet", "endloop", "endsolid", "f", "facet", "format", "g",
    "illum", "l", "loop", "map_Bump", "map_Ka", "map_Kd", "map_Ke",
    "map_Ks", "map_bump", "map_d", "mtllib", "newmtl", "norm", "normal",
    "o", "outer", "p", "ply", "property", "s", "solid", "usemtl", "v",
    "vertex", "vn", "vp", "vt",
};

static const char *const kObjStrDirs[] = {
    "bump", "decal", "disp", "g", "map_Bump", "map_Ka", "map_Kd", "map_Ke", "map_Ks",
    "map_bump", "map_d", "mtllib", "newmtl", "norm", "o", "usemtl",
};

static const char *const kLogErrWords[] = {
    "alert", "crit", "critical", "emerg", "err", "error", "fail", "failed", "fatal", "panic",
};

static const char *const kLogWarnWords[] = {
    "warn", "warning",
};

static const char *const kLogInfoWords[] = {
    "info", "notice",
};

static const char *const kLogDbgWords[] = {
    "debug", "trace", "verbose",
};

static const char *const kLogMonths[] = {
    "apr", "aug", "dec", "feb", "jan", "jul", "jun", "mar", "may", "nov", "oct", "sep",
};

static b32 syn_v2_verify_tables_sorted(void) {
    static const SynWordList kLists[] = {
        SYN_V2_WLIST(kKwGd),
        SYN_V2_WLIST(kTyGd),
        SYN_V2_WLIST(kKwMakeDir),
        SYN_V2_WLIST(kKwDot),
        SYN_V2_WLIST(kTyDot),
        SYN_V2_WLIST(kKwObj),
        SYN_V2_WLIST(kObjStrDirs),
        SYN_V2_WLIST(kLogErrWords),
        SYN_V2_WLIST(kLogWarnWords),
        SYN_V2_WLIST(kLogInfoWords),
        SYN_V2_WLIST(kLogDbgWords),
        SYN_V2_WLIST(kLogMonths),
    };
    for (isize i = 0; i < countof(kLists); ++i) {
        if (!syn_list_is_sorted(kLists[i])) return 0;
    }
    return 1;
}

static Str syn_v2_lang_label(SynLang lang) {
    switch (lang) {
    case SYN_LANG_XML:      return STR("XML");
    case SYN_LANG_MAKEFILE: return STR("Makefile");
    case SYN_LANG_GDSCRIPT: return STR("GDScript");
    case SYN_LANG_TSCN:     return STR("Godot Scene");
    case SYN_LANG_LOG:      return STR("Log");
    case SYN_LANG_DOT:      return STR("Graphviz DOT");
    case SYN_LANG_OBJ:      return STR("Wavefront OBJ/MTL");
    default:                return STR_EMPTY;
    }
}

static const SynLangSpec *syn_v2_lang_spec(SynLang lang) {
    if (lang == SYN_LANG_GDSCRIPT) return &kSynSpecGd;
    return 0;
}

static b32 syn_v2_detect_basename(Str base, SynLang *out) {
    for (isize i = 0; i < countof(kSynV2FileNames); ++i) {
        if (str_eq(base, str_from_cstr(kSynV2FileNames[i].ext))) {
            *out = kSynV2FileNames[i].lang;
            return 1;
        }
    }
    return 0;
}

static b32 syn_v2_lookup_ext(Str key, SynLang *out) {
    return syn_lookup_ext_table(kSynV2ExtTable, countof(kSynV2ExtTable), key, out);
}

static b32 syn_v2_lookup_tag(Str key, SynLang *out) {
    return syn_lookup_ext_table(kSynV2TagAliases, countof(kSynV2TagAliases), key, out);
}

static Str syn_v2_comment_prefix(SynLang lang) {
    switch (lang) {
    case SYN_LANG_MAKEFILE:
    case SYN_LANG_GDSCRIPT:
    case SYN_LANG_LOG:
    case SYN_LANG_OBJ:
        return STR("# ");
    case SYN_LANG_TSCN:
        return STR("; ");
    case SYN_LANG_XML:
        return STR("<!-- ");
    case SYN_LANG_DOT:
        return STR("// ");
    default:
        return STR_EMPTY;
    }
}

/* ---- 1. XML / XAML / csproj / SVG Tokenizer ---- */

static b32 syn_xml_is_name_ch(u8 c) {
    return ascii_is_alnum(c) || c == '-' || c == '_' || c == ':' || c == '.';
}

static i32 syn_tokenize_xml(const u8 *d, i32 len, SynSpan *out, i32 max_spans) {
    i32 out_n = 0;
    i32 i = 0;
    for (i32 iter = 0; iter < len && i < len && out_n < max_spans; ++iter) {
        i32 prev = i;
        if (d[i] == '<') {
            if (SYN_AT(d, len, i, "<![CDATA[")) {
                i32 open_end = i + SYN_V2_CDATA_OPEN_LEN;
                syn_push_span(out, &out_n, max_spans, i, open_end, SYN_PREPROC, len);
                i32 ce = syn_scan_delim3(d, len, open_end, ']', ']', '>');
                if (ce >= open_end + SYN_V2_CDATA_END_LEN &&
                    d[ce - SYN_V2_CDATA_END_LEN] == ']' && d[ce - 2] == ']' && d[ce - 1] == '>') {
                    syn_push_span(out, &out_n, max_spans, open_end, ce - SYN_V2_CDATA_END_LEN, SYN_STRING, len);
                    syn_push_span(out, &out_n, max_spans, ce - SYN_V2_CDATA_END_LEN, ce, SYN_PREPROC, len);
                } else {
                    syn_push_span(out, &out_n, max_spans, open_end, ce, SYN_STRING, len);
                }
                i = ce;
            } else if (i + SYN_V2_XML_CMT_LEN <= len &&
                       d[i + 1] == '!' && d[i + 2] == '-' && d[i + SYN_V2_CDATA_END_LEN] == '-') {
                i32 c0 = i;
                i = syn_scan_delim3(d, len, i + SYN_V2_XML_CMT_LEN, '-', '-', '>');
                syn_push_span(out, &out_n, max_spans, c0, i, SYN_COMMENT, len);
            } else {
                i32 t0 = i++;
                b32 is_pi = (i < len && d[i] == '?');
                b32 is_decl = (i < len && d[i] == '!');
                if (i < len && (d[i] == '/' || is_pi || is_decl)) i++;
                for (i32 s = 0; s < len && i < len && syn_xml_is_name_ch(d[i]); ++s) i++;
                SynTokKind tk = (is_pi || is_decl) ? SYN_PREPROC : SYN_KEYWORD;
                syn_push_span(out, &out_n, max_spans, t0, i, tk, len);
                for (i32 s = 0; s < len && i < len && d[i] != '>' && out_n < max_spans; ++s) {
                    if (is_pi && d[i] == '?' && i + 1 < len && d[i + 1] == '>') break;
                    if (!is_pi && d[i] == '/' && i + 1 < len && d[i + 1] == '>') break;
                    if (d[i] == '"' || d[i] == '\'') {
                        i32 s0 = i;
                        i = syn_scan_quoted(d, len, i, d[i], 0, 0);
                        syn_push_span(out, &out_n, max_spans, s0, i, SYN_STRING, len);
                    } else if (syn_is_ident_start(d[i])) {
                        i32 a0 = i;
                        for (i32 k = 0; k < len && i < len && syn_xml_is_name_ch(d[i]); ++k) i++;
                        syn_push_span(out, &out_n, max_spans, a0, i, SYN_TYPE, len);
                    } else if (d[i] == '=') {
                        syn_push_span(out, &out_n, max_spans, i, i + 1, SYN_PUNCT, len);
                        i++;
                    } else {
                        i++;
                    }
                }
                if (i + 1 < len && ((is_pi && d[i] == '?') || (!is_pi && d[i] == '/')) && d[i + 1] == '>') {
                    syn_push_span(out, &out_n, max_spans, i, i + 2, tk, len);
                    i += 2;
                } else if (i < len && d[i] == '>') {
                    syn_push_span(out, &out_n, max_spans, i, i + 1, tk, len);
                    i++;
                }
            }
        } else if (d[i] == '&') {
            i32 p = i + 1;
            if (p < len && d[p] == '#') p++;
            for (i32 s = 0; s < SYN_V2_XML_ENT_MAX && p < len && ascii_is_alnum(d[p]); ++s) p++;
            if (p > i + 1 && p < len && d[p] == ';') {
                syn_push_span(out, &out_n, max_spans, i, p + 1, SYN_PREPROC, len);
                i = p + 1;
            } else {
                i++;
            }
        } else {
            i++;
        }
        if (i <= prev) i = prev + 1;
    }
    return out_n;
}

/* ---- 2. Makefile Tokenizer ---- */

static i32 syn_make_scan_var(const u8 *d, i32 le, i32 pos) {
    if (pos + 1 >= le || d[pos] != '$') return pos;
    u8 nx = d[pos + 1];
    if (nx == '$') return pos + 2;
    if (nx == '(' || nx == '{') {
        u8 open = nx;
        u8 close = (open == '(') ? ')' : '}';
        i32 p = pos + 2;
        i32 depth = 1;
        for (i32 s = 0; s < le - pos && p < le && depth > 0; ++s) {
            if (d[p] == open && depth < SYN_V2_MAKE_DEPTH_MAX) depth++;
            else if (d[p] == close) depth--;
            p++;
        }
        return p;
    }
    return pos + 2;
}

static void syn_make_scan_inline(const u8 *d, i32 len, i32 start, i32 le,
                                 SynSpan *out, i32 *out_n, i32 max_spans) {
    i32 p = start;
    for (i32 iter = 0; iter < le - start && p < le && *out_n < max_spans; ++iter) {
        i32 prev = p;
        u8 c = d[p];
        if (c == '#') {
            syn_push_span(out, out_n, max_spans, p, le, SYN_COMMENT, len);
            break;
        }
        if (c == '$' && p + 1 < le) {
            i32 ve = syn_make_scan_var(d, le, p);
            SynTokKind vk = (d[p + 1] == '$') ? SYN_PUNCT : SYN_TYPE;
            syn_push_span(out, out_n, max_spans, p, ve, vk, len);
            p = ve;
        } else if (c == '"' || c == '\'') {
            i32 se = syn_scan_quoted(d, le, p, c, 0, c == '"');
            syn_push_span(out, out_n, max_spans, p, se, SYN_STRING, len);
            p = se;
        } else {
            p++;
        }
        if (p <= prev) p = prev + 1;
    }
}

static i32 syn_tokenize_makefile(const u8 *d, i32 len, SynSpan *out, i32 max_spans) {
    SynWordList dir_wl = SYN_V2_WLIST(kKwMakeDir);
    i32 out_n = 0;
    i32 pos = 0;
    for (i32 iter = 0; iter < len && pos < len && out_n < max_spans; ++iter) {
        i32 ls = 0;
        i32 le = 0;
        syn_next_line(d, len, &pos, &ls, &le);
        if (ls >= le) continue;
        if (d[ls] == '\t') {
            i32 p = syn_skip_hws(d, le, ls + 1);
            if (p < le && (d[p] == '@' || d[p] == '-' || d[p] == '+')) {
                syn_push_span(out, &out_n, max_spans, p, p + 1, SYN_PREPROC, len);
                p++;
            }
            syn_make_scan_inline(d, len, p, le, out, &out_n, max_spans);
            continue;
        }
        i32 p = syn_skip_hws(d, le, ls);
        if (p >= le) continue;
        if (d[p] == '#') {
            syn_push_span(out, &out_n, max_spans, p, le, SYN_COMMENT, len);
            continue;
        }
        i32 d0 = p;
        if (d[d0] == '-' && d0 + 1 < le && ascii_is_alpha(d[d0 + 1])) d0++;
        i32 d1 = d0;
        for (i32 s = 0; s < SYN_MAX_IDENT_LEN && d1 < le && (ascii_is_alnum(d[d1]) || d[d1] == '_'); ++s) d1++;
        if (d1 > d0 && (d1 >= le || d[d1] == ' ' || d[d1] == '\t' || d[d1] == '(') &&
            syn_wlist_contains(dir_wl, d + d0, d1 - d0, 0)) {
            syn_push_span(out, &out_n, max_spans, p, d1, SYN_PREPROC, len);
            syn_make_scan_inline(d, len, d1, le, out, &out_n, max_spans);
            continue;
        }
        i32 eq_pos = IDX_NONE;
        i32 eq_len = 0;
        i32 col_pos = IDX_NONE;
        i32 q = p;
        for (i32 s = 0; s < le - p && q < le; ++s) {
            u8 c = d[q];
            if (c == '#') break;
            if (c == '$' && q + 1 < le) {
                q = syn_make_scan_var(d, le, q);
                continue;
            }
            if ((c == ':' || c == '+' || c == '?' || c == '!') && q + 1 < le && d[q + 1] == '=') {
                eq_pos = q;
                eq_len = 2;
                break;
            }
            if (c == ':' && q + 2 < le && d[q + 1] == ':' && d[q + 2] == '=') {
                eq_pos = q;
                eq_len = SYN_V2_CDATA_END_LEN;
                break;
            }
            if (c == '=') {
                eq_pos = q;
                eq_len = 1;
                break;
            }
            if (c == ':' && col_pos < 0) col_pos = q;
            q++;
        }
        if (eq_pos > p) {
            i32 lhs_e = eq_pos;
            while (lhs_e > p && (d[lhs_e - 1] == ' ' || d[lhs_e - 1] == '\t')) lhs_e--;
            syn_push_span(out, &out_n, max_spans, p, lhs_e, SYN_TYPE, len);
            syn_push_span(out, &out_n, max_spans, eq_pos, eq_pos + eq_len, SYN_PUNCT, len);
            syn_make_scan_inline(d, len, eq_pos + eq_len, le, out, &out_n, max_spans);
        } else if (col_pos > p) {
            i32 tgt_e = col_pos;
            while (tgt_e > p && (d[tgt_e - 1] == ' ' || d[tgt_e - 1] == '\t')) tgt_e--;
            SynTokKind tk = (d[p] == '.') ? SYN_PREPROC : SYN_FUNC;
            syn_push_span(out, &out_n, max_spans, p, tgt_e, tk, len);
            i32 clen = (col_pos + 1 < le && d[col_pos + 1] == ':') ? 2 : 1;
            syn_push_span(out, &out_n, max_spans, col_pos, col_pos + clen, SYN_PUNCT, len);
            syn_make_scan_inline(d, len, col_pos + clen, le, out, &out_n, max_spans);
        } else {
            syn_make_scan_inline(d, len, p, le, out, &out_n, max_spans);
        }
    }
    return out_n;
}

/* ---- 3. Godot Scene / Resource (.tscn / .tres / .godot / .import) Tokenizer ---- */

static b32 syn_tscn_is_key_ch(u8 c) {
    return ascii_is_alnum(c) || c == '_' || c == '/' || c == '.' || c == '-';
}

static void syn_tscn_scan_vals(const u8 *d, i32 len, i32 start, i32 le, b32 in_hdr,
                               SynSpan *out, i32 *out_n, i32 max_spans) {
    i32 p = start;
    for (i32 iter = 0; iter < le - start && p < le && *out_n < max_spans; ++iter) {
        i32 prev = p;
        u8 c = d[p];
        if (c == ' ' || c == '\t') {
            p++;
            continue;
        }
        if (c == ';' || c == '#') {
            syn_push_span(out, out_n, max_spans, p, le, SYN_COMMENT, len);
            break;
        }
        if (in_hdr && c == ']') {
            syn_push_span(out, out_n, max_spans, p, p + 1, SYN_PREPROC, len);
            p++;
            in_hdr = 0;
        } else if (c == '"' || c == '\'') {
            i32 se = syn_scan_quoted(d, le, p, c, 0, 1);
            syn_push_span(out, out_n, max_spans, p, se, SYN_STRING, len);
            p = se;
        } else if (ascii_is_digit(c) ||
                   ((c == '-' || c == '+') && p + 1 < le && ascii_is_digit(d[p + 1]))) {
            i32 n0 = p;
            if (c == '-' || c == '+') p++;
            p = syn_scan_number(d, le, p, 0);
            syn_push_span(out, out_n, max_spans, n0, p, SYN_NUMBER, len);
        } else if (syn_is_ident_start(c)) {
            i32 w0 = p;
            for (i32 s = 0; s < SYN_MAX_IDENT_LEN && p < le && (ascii_is_alnum(d[p]) || d[p] == '_'); ++s) p++;
            i32 wlen = p - w0;
            i32 nx = syn_skip_hws(d, le, p);
            if (in_hdr && nx < le && d[nx] == '=') {
                syn_push_span(out, out_n, max_spans, w0, p, SYN_KEYWORD, len);
            } else if (nx < le && d[nx] == '(') {
                syn_push_span(out, out_n, max_spans, w0, p, SYN_FUNC, len);
            } else if (syn_cmp_word(d + w0, wlen, "true", 0) == 0 ||
                       syn_cmp_word(d + w0, wlen, "false", 0) == 0 ||
                       syn_cmp_word(d + w0, wlen, "null", 0) == 0) {
                syn_push_span(out, out_n, max_spans, w0, p, SYN_TYPE, len);
            }
        } else if (c == '=' || c == '(' || c == ')' || c == '{' || c == '}' ||
                   c == '[' || c == ']' || c == ',' || c == ':') {
            syn_push_span(out, out_n, max_spans, p, p + 1, SYN_PUNCT, len);
            p++;
        } else {
            p++;
        }
        if (p <= prev) p = prev + 1;
    }
}

static i32 syn_tokenize_tscn(const u8 *d, i32 len, SynSpan *out, i32 max_spans) {
    i32 out_n = 0;
    i32 pos = 0;
    for (i32 iter = 0; iter < len && pos < len && out_n < max_spans; ++iter) {
        i32 ls = 0;
        i32 le = 0;
        syn_next_line(d, len, &pos, &ls, &le);
        i32 p = syn_skip_hws(d, le, ls);
        if (p >= le) continue;
        if (d[p] == ';' || d[p] == '#') {
            syn_push_span(out, &out_n, max_spans, p, le, SYN_COMMENT, len);
            continue;
        }
        if (d[p] == '[') {
            i32 h0 = p++;
            for (i32 s = 0; s < SYN_MAX_IDENT_LEN && p < le && syn_tscn_is_key_ch(d[p]); ++s) p++;
            if (p < le && d[p] == ']') {
                p++;
                syn_push_span(out, &out_n, max_spans, h0, p, SYN_PREPROC, len);
                syn_tscn_scan_vals(d, len, p, le, 0, out, &out_n, max_spans);
            } else {
                syn_push_span(out, &out_n, max_spans, h0, p, SYN_PREPROC, len);
                syn_tscn_scan_vals(d, len, p, le, 1, out, &out_n, max_spans);
            }
            continue;
        }
        if (syn_is_ident_start(d[p]) || d[p] == '"') {
            i32 k0 = p;
            i32 k1 = (d[p] == '"') ? syn_scan_quoted(d, le, p, '"', 0, 1) : p;
            if (d[p] != '"') {
                for (i32 s = 0; s < SYN_MAX_IDENT_LEN && k1 < le && syn_tscn_is_key_ch(d[k1]); ++s) k1++;
            }
            i32 eq = syn_skip_hws(d, le, k1);
            if (k1 > k0 && eq < le && d[eq] == '=' && (eq + 1 >= le || d[eq + 1] != '=')) {
                syn_push_span(out, &out_n, max_spans, k0, k1, SYN_KEYWORD, len);
                syn_push_span(out, &out_n, max_spans, eq, eq + 1, SYN_PUNCT, len);
                syn_tscn_scan_vals(d, len, eq + 1, le, 0, out, &out_n, max_spans);
                continue;
            }
        }
        syn_tscn_scan_vals(d, len, p, le, 0, out, &out_n, max_spans);
    }
    return out_n;
}

/* ---- 4. Smart Standards-Aware Log Tokenizer ---- */

static SynTokKind syn_log_severity_kind(const u8 *w, i32 wlen) {
    if (syn_wlist_contains((SynWordList)SYN_V2_WLIST(kLogErrWords), w, wlen, 1)) return SYN_PREPROC;
    if (syn_wlist_contains((SynWordList)SYN_V2_WLIST(kLogWarnWords), w, wlen, 1)) return SYN_KEYWORD;
    if (syn_wlist_contains((SynWordList)SYN_V2_WLIST(kLogInfoWords), w, wlen, 1)) return SYN_TYPE;
    if (syn_wlist_contains((SynWordList)SYN_V2_WLIST(kLogDbgWords), w, wlen, 1)) return SYN_COMMENT;
    return SYN_PLAIN;
}

static i32 syn_log_scan_time(const u8 *d, i32 le, i32 pos) {
    if (pos + SYN_TOML_TIME_LEN > le) return pos;
    if (!syn_toml_is_digits(d, le, pos, 2) || d[pos + 2] != ':' ||
        !syn_toml_is_digits(d, le, pos + SYN_TOML_TIME_M_OFF, 2) ||
        d[pos + SYN_TOML_DATE_D2_OFF] != ':' ||
        !syn_toml_is_digits(d, le, pos + SYN_TOML_TIME_S_OFF, 2)) {
        return pos;
    }
    i32 p = pos + SYN_TOML_TIME_LEN;
    if (p + 1 < le && (d[p] == '.' || d[p] == ',') && ascii_is_digit(d[p + 1])) {
        p++;
        for (i32 s = 0; s < SYN_MAX_IDENT_LEN && p < le && ascii_is_digit(d[p]); ++s) p++;
    }
    return p;
}

static i32 syn_log_scan_tz(const u8 *d, i32 le, i32 pos) {
    if (pos >= le) return pos;
    if (d[pos] == 'Z' || d[pos] == 'z') return pos + 1;
    if (d[pos] == '+' || d[pos] == '-') {
        if (pos + SYN_TOML_TZ_OFF_LEN <= le && syn_toml_is_digits(d, le, pos + 1, 2) &&
            d[pos + SYN_TOML_TIME_M_OFF] == ':' && syn_toml_is_digits(d, le, pos + SYN_V2_LOG_YEAR_LEN, 2)) {
            return pos + SYN_TOML_TZ_OFF_LEN;
        }
        if (pos + SYN_V2_LOG_TZ_LEN <= le && syn_toml_is_digits(d, le, pos + 1, SYN_V2_LOG_YEAR_LEN)) {
            return pos + SYN_V2_LOG_TZ_LEN;
        }
    }
    return pos;
}

static i32 syn_log_scan_iso_ts(const u8 *d, i32 le, i32 pos) {
    if (pos + SYN_TOML_DATE_LEN <= le &&
        syn_toml_is_digits(d, le, pos, SYN_V2_LOG_YEAR_LEN) &&
        (d[pos + SYN_V2_LOG_YEAR_LEN] == '-' || d[pos + SYN_V2_LOG_YEAR_LEN] == '/') &&
        syn_toml_is_digits(d, le, pos + SYN_TOML_DATE_D2_OFF, 2) &&
        d[pos + SYN_TOML_DATE_D3_OFF - 1] == d[pos + SYN_V2_LOG_YEAR_LEN] &&
        syn_toml_is_digits(d, le, pos + SYN_TOML_DATE_D3_OFF, 2)) {
        i32 p = pos + SYN_TOML_DATE_LEN;
        if (p + 1 < le && (d[p] == 'T' || d[p] == 't' || d[p] == ' ')) {
            i32 tp = syn_log_scan_time(d, le, p + 1);
            if (tp > p + 1) p = syn_log_scan_tz(d, le, tp);
        }
        return p;
    }
    return pos;
}

static i32 syn_log_scan_clf_ts(const u8 *d, i32 le, i32 pos) {
    if (pos + SYN_V2_LOG_CLF_MIN > le) return pos;
    if (!syn_toml_is_digits(d, le, pos, 2) || d[pos + 2] != '/') return pos;
    if (!syn_wlist_contains((SynWordList)SYN_V2_WLIST(kLogMonths), d + pos + SYN_V2_LOG_MON_LEN, SYN_V2_LOG_MON_LEN, 1)) {
        return pos;
    }
    i32 y0 = pos + SYN_V2_LOG_MON_LEN + SYN_V2_LOG_MON_LEN + 1;
    if (d[y0 - 1] != '/' || !syn_toml_is_digits(d, le, y0, SYN_V2_LOG_YEAR_LEN) ||
        d[y0 + SYN_V2_LOG_YEAR_LEN] != ':') {
        return pos;
    }
    i32 tp = syn_log_scan_time(d, le, y0 + SYN_V2_LOG_YEAR_LEN + 1);
    if (tp <= y0 + SYN_V2_LOG_YEAR_LEN + 1) return pos;
    i32 sp = syn_skip_hws(d, le, tp);
    i32 tz = syn_log_scan_tz(d, le, sp);
    return (tz > sp) ? tz : tp;
}

static i32 syn_log_scan_syslog_ts(const u8 *d, i32 le, i32 pos) {
    if (pos + SYN_V2_LOG_MON_LEN + 2 >= le) return pos;
    if (!syn_wlist_contains((SynWordList)SYN_V2_WLIST(kLogMonths), d + pos, SYN_V2_LOG_MON_LEN, 1)) return pos;
    i32 p = pos + SYN_V2_LOG_MON_LEN;
    if (p >= le || d[p] != ' ') return pos;
    while (p < le && d[p] == ' ') p++;
    i32 d0 = p;
    while (p < le && ascii_is_digit(d[p]) && p - d0 < 2) p++;
    if (p == d0 || p >= le || d[p] != ' ') return pos;
    while (p < le && d[p] == ' ') p++;
    i32 tp = syn_log_scan_time(d, le, p);
    return (tp > p) ? tp : pos;
}

static b32 syn_log_is_uuid(const u8 *d, i32 le, i32 pos) {
    if (pos + SYN_V2_LOG_UUID_LEN > le) return 0;
    for (i32 k = 0; k < SYN_V2_LOG_UUID_LEN; ++k) {
        u8 c = d[pos + k];
        if (k == SYN_V2_LOG_U_G1 || k == SYN_V2_LOG_U_G2 ||
            k == SYN_V2_LOG_U_G3 || k == SYN_V2_LOG_U_G4) {
            if (c != '-') return 0;
        } else if (!ascii_is_xdigit(c)) {
            return 0;
        }
    }
    return syn_is_word_boundary(d, le, pos, pos + SYN_V2_LOG_UUID_LEN);
}

static i32 syn_log_scan_ipv4(const u8 *d, i32 le, i32 pos) {
    i32 p = pos;
    for (i32 part = 0; part < SYN_V2_LOG_IPV4_PARTS; ++part) {
        i32 d0 = p;
        while (p < le && ascii_is_digit(d[p]) && p - d0 < SYN_V2_LOG_OCTET_MAX) p++;
        if (p == d0) return pos;
        if (part < SYN_V2_LOG_IPV4_PARTS - 1) {
            if (p >= le || d[p] != '.') return pos;
            p++;
        }
    }
    if (p < le && (ascii_is_digit(d[p]) || d[p] == '.')) return pos;
    if (p + 1 < le && (d[p] == ':' || d[p] == '/') && ascii_is_digit(d[p + 1])) {
        p++;
        i32 pd0 = p;
        while (p < le && ascii_is_digit(d[p]) && p - pd0 < SYN_V2_LOG_PORT_MAX) p++;
    }
    return p;
}

static i32 syn_tokenize_log(const u8 *d, i32 len, SynSpan *out, i32 max_spans) {
    i32 out_n = 0;
    i32 pos = 0;
    for (i32 iter = 0; iter < len && pos < len && out_n < max_spans; ++iter) {
        i32 ls = 0;
        i32 le = 0;
        syn_next_line(d, len, &pos, &ls, &le);
        i32 i = ls;
        if (i < le && d[i] == '<') {
            i32 q = i + 1;
            while (q < le && ascii_is_digit(d[q]) && q - (i + 1) < SYN_V2_PRI_MAX_DIG) q++;
            if (q > i + 1 && q < le && d[q] == '>') {
                q++;
                if (q < le && ascii_is_digit(d[q])) q++;
                syn_push_span(out, &out_n, max_spans, i, q, SYN_PUNCT, len);
                i = q;
            }
        }
        for (i32 li = 0; li < le - ls && i < le && out_n < max_spans; ++li) {
            i32 prev = i;
            u8 c = d[i];
            if (c == ' ' || c == '\t') {
                i++;
                continue;
            }
            if (c == '[') {
                i32 rb = IDX_NONE;
                i32 lim = i32_min(le, i + SYN_V2_LOG_TAG_MAX);
                for (i32 q = i + 1; q < lim; ++q) {
                    if (d[q] == ']') {
                        rb = q;
                        break;
                    }
                }
                if (rb > i + 1) {
                    i32 t0 = syn_skip_hws(d, rb, i + 1);
                    i32 t1 = rb;
                    while (t1 > t0 && (d[t1 - 1] == ' ' || d[t1 - 1] == '\t')) t1--;
                    SynTokKind bk = SYN_PLAIN;
                    if (syn_log_scan_iso_ts(d, t1, t0) > t0 || syn_log_scan_clf_ts(d, t1, t0) > t0 ||
                        syn_log_scan_time(d, t1, t0) > t0) {
                        bk = SYN_NUMBER;
                    } else {
                        bk = syn_log_severity_kind(d + t0, t1 - t0);
                        if (bk == SYN_PLAIN) {
                            b32 has_eq_or_q = 0;
                            for (i32 q = t0; q < t1; ++q) {
                                if (d[q] == '=' || d[q] == '"') has_eq_or_q = 1;
                            }
                            if (!has_eq_or_q) bk = SYN_TYPE;
                        }
                    }
                    if (bk != SYN_PLAIN) {
                        syn_push_span(out, &out_n, max_spans, i, rb + 1, bk, len);
                        i = rb + 1;
                        continue;
                    }
                }
                i++;
            } else if (c == '"') {
                i32 se = syn_scan_quoted(d, le, i, '"', 0, 1);
                syn_push_span(out, &out_n, max_spans, i, se, SYN_STRING, len);
                i = se;
            } else if (c == '\'' && (i == ls || d[i - 1] == ' ' || d[i - 1] == '=' || d[i - 1] == ',')) {
                i32 se = syn_scan_quoted(d, le, i, '\'', 0, 1);
                syn_push_span(out, &out_n, max_spans, i, se, SYN_STRING, len);
                i = se;
            } else if (ascii_is_xdigit(c) && (i == ls || !ascii_is_alnum(d[i - 1])) &&
                       syn_log_is_uuid(d, le, i)) {
                syn_push_span(out, &out_n, max_spans, i, i + SYN_V2_LOG_UUID_LEN, SYN_NUMBER, len);
                i += SYN_V2_LOG_UUID_LEN;
            } else if (ascii_is_digit(c)) {
                i32 te = syn_log_scan_iso_ts(d, le, i);
                if (te <= i) te = syn_log_scan_clf_ts(d, le, i);
                if (te <= i && (i == ls || d[i - 1] == ' ' || d[i - 1] == '\t' || d[i - 1] == '=' || d[i - 1] == '[')) {
                    te = syn_log_scan_time(d, le, i);
                }
                if (te > i) {
                    syn_push_span(out, &out_n, max_spans, i, te, SYN_NUMBER, len);
                    i = te;
                } else {
                    i32 ip = syn_log_scan_ipv4(d, le, i);
                    if (ip > i) {
                        syn_push_span(out, &out_n, max_spans, i, ip, SYN_NUMBER, len);
                        i = ip;
                    } else {
                        i32 ne = syn_scan_number(d, le, i, 0);
                        for (i32 u = 0; u < SYN_V2_LOG_UNIT_MAX && ne < le &&
                             (ascii_is_alpha(d[ne]) || d[ne] == '%'); ++u) {
                            ne++;
                        }
                        syn_push_span(out, &out_n, max_spans, i, ne, SYN_NUMBER, len);
                        i = ne;
                    }
                }
            } else if (syn_is_ident_start(c)) {
                i32 st = syn_log_scan_syslog_ts(d, le, i);
                if (st > i) {
                    syn_push_span(out, &out_n, max_spans, i, st, SYN_NUMBER, len);
                    i = st;
                    continue;
                }
                i32 w0 = i;
                for (i32 s = 0; s < SYN_MAX_IDENT_LEN && i < le &&
                     (ascii_is_alnum(d[i]) || d[i] == '_' || d[i] == '-' || d[i] == '.'); ++s) {
                    i++;
                }
                i32 wlen = i - w0;
                if (i < le && d[i] == '=' && (i + 1 >= le || d[i + 1] != '=')) {
                    syn_push_span(out, &out_n, max_spans, w0, i, SYN_FUNC, len);
                    syn_push_span(out, &out_n, max_spans, i, i + 1, SYN_PUNCT, len);
                    i++;
                } else {
                    SynTokKind sk = syn_log_severity_kind(d + w0, wlen);
                    if (sk != SYN_PLAIN) {
                        syn_push_span(out, &out_n, max_spans, w0, i, sk, len);
                    } else if (i < le && d[i] == ':' && (i + 1 >= le || d[i + 1] == ' ' || d[i + 1] == '\t') &&
                               w0 - ls < SYN_V2_LOG_SVC_MAX) {
                        syn_push_span(out, &out_n, max_spans, w0, i, SYN_TYPE, len);
                    }
                }
            } else {
                i++;
            }
            if (i <= prev) i = prev + 1;
        }
    }
    return out_n;
}

/* ---- 5. Graphviz DOT Tokenizer ---- */

static i32 syn_tokenize_dot(const u8 *d, i32 len, SynSpan *out, i32 max_spans) {
    SynWordList kw_wl = SYN_V2_WLIST(kKwDot);
    SynWordList ty_wl = SYN_V2_WLIST(kTyDot);
    i32 out_n = 0;
    i32 i = 0;
    for (i32 iter = 0; iter < len && i < len && out_n < max_spans; ++iter) {
        i32 prev = i;
        u8 c = d[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            i++;
            continue;
        }
        if (c == '/' && i + 1 < len && d[i + 1] == '/') {
            i32 e = syn_scan_to_eol(d, len, i + 2);
            syn_push_span(out, &out_n, max_spans, i, e, SYN_COMMENT, len);
            i = e;
        } else if (c == '/' && i + 1 < len && d[i + 1] == '*') {
            i32 e = syn_scan_delim2(d, len, i + 2, '*', '/');
            syn_push_span(out, &out_n, max_spans, i, e, SYN_COMMENT, len);
            i = e;
        } else if (c == '#') {
            i32 e = syn_scan_to_eol(d, len, i + 1);
            syn_push_span(out, &out_n, max_spans, i, e, SYN_COMMENT, len);
            i = e;
        } else if (c == '"') {
            i32 e = syn_scan_quoted(d, len, i, '"', 0, 1);
            syn_push_span(out, &out_n, max_spans, i, e, SYN_STRING, len);
            i = e;
        } else if (c == '-' && i + 1 < len && (d[i + 1] == '>' || d[i + 1] == '-')) {
            syn_push_span(out, &out_n, max_spans, i, i + 2, SYN_KEYWORD, len);
            i += 2;
        } else if (ascii_is_digit(c) || (c == '-' && i + 1 < len && ascii_is_digit(d[i + 1]))) {
            i32 n0 = i;
            if (c == '-') i++;
            i = syn_scan_number(d, len, i, 0);
            syn_push_span(out, &out_n, max_spans, n0, i, SYN_NUMBER, len);
        } else if (syn_is_ident_start(c)) {
            i32 w0 = i;
            for (i32 s = 0; s < SYN_MAX_IDENT_LEN && i < len && (ascii_is_alnum(d[i]) || d[i] == '_'); ++s) i++;
            i32 wlen = i - w0;
            if (syn_wlist_contains(kw_wl, d + w0, wlen, 1)) {
                syn_push_span(out, &out_n, max_spans, w0, i, SYN_KEYWORD, len);
            } else if (syn_wlist_contains(ty_wl, d + w0, wlen, 1)) {
                syn_push_span(out, &out_n, max_spans, w0, i, SYN_TYPE, len);
            }
        } else if (c == '{' || c == '}' || c == '[' || c == ']' || c == ';' || c == '=' || c == ',') {
            syn_push_span(out, &out_n, max_spans, i, i + 1, SYN_PUNCT, len);
            i++;
        } else {
            i++;
        }
        if (i <= prev) i = prev + 1;
    }
    return out_n;
}

/* ---- 6. Wavefront OBJ / MTL Tokenizer ---- */

static i32 syn_tokenize_obj(const u8 *d, i32 len, SynSpan *out, i32 max_spans) {
    SynWordList kw_wl = SYN_V2_WLIST(kKwObj);
    SynWordList str_wl = SYN_V2_WLIST(kObjStrDirs);
    i32 out_n = 0;
    i32 pos = 0;
    for (i32 iter = 0; iter < len && pos < len && out_n < max_spans; ++iter) {
        i32 ls = 0;
        i32 le = 0;
        syn_next_line(d, len, &pos, &ls, &le);
        i32 p = syn_skip_hws(d, le, ls);
        if (p >= le) continue;
        if (d[p] == '#') {
            syn_push_span(out, &out_n, max_spans, p, le, SYN_COMMENT, len);
            continue;
        }
        i32 w0 = p;
        for (i32 s = 0; s < SYN_MAX_IDENT_LEN && p < le && d[p] != ' ' && d[p] != '\t' && d[p] != '#'; ++s) p++;
        i32 wlen = p - w0;
        b32 is_str_arg = 0;
        if (syn_wlist_contains(kw_wl, d + w0, wlen, 0)) {
            syn_push_span(out, &out_n, max_spans, w0, p, SYN_KEYWORD, len);
            is_str_arg = syn_wlist_contains(str_wl, d + w0, wlen, 0);
        }
        p = syn_skip_hws(d, le, p);
        if (is_str_arg && p < le) {
            i32 cmt = p;
            while (cmt < le && d[cmt] != '#') cmt++;
            i32 arg_e = cmt;
            while (arg_e > p && (d[arg_e - 1] == ' ' || d[arg_e - 1] == '\t')) arg_e--;
            if (arg_e > p) syn_push_span(out, &out_n, max_spans, p, arg_e, SYN_STRING, len);
            if (cmt < le) syn_push_span(out, &out_n, max_spans, cmt, le, SYN_COMMENT, len);
            continue;
        }
        i32 rem_cap = le - p;
        for (i32 li = 0; li < rem_cap && p < le && out_n < max_spans; ++li) {
            i32 prev = p;
            u8 c = d[p];
            if (c == ' ' || c == '\t') {
                p++;
                continue;
            }
            if (c == '#') {
                syn_push_span(out, &out_n, max_spans, p, le, SYN_COMMENT, len);
                break;
            }
            if (c == '/') {
                syn_push_span(out, &out_n, max_spans, p, p + 1, SYN_PUNCT, len);
                p++;
            } else if (ascii_is_digit(c) ||
                       ((c == '-' || c == '+') && p + 1 < le && (ascii_is_digit(d[p + 1]) || d[p + 1] == '.')) ||
                       (c == '.' && p + 1 < le && ascii_is_digit(d[p + 1]))) {
                i32 n0 = p;
                if (c == '-' || c == '+') p++;
                p = syn_scan_number(d, le, p, 0);
                syn_push_span(out, &out_n, max_spans, n0, p, SYN_NUMBER, len);
            } else if (syn_is_ident_start(c)) {
                i32 a0 = p;
                for (i32 s = 0; s < SYN_MAX_IDENT_LEN && p < le && (ascii_is_alnum(d[p]) || d[p] == '_'); ++s) p++;
                if (syn_cmp_word(d + a0, p - a0, "off", 1) == 0 || syn_cmp_word(d + a0, p - a0, "on", 1) == 0) {
                    syn_push_span(out, &out_n, max_spans, a0, p, SYN_TYPE, len);
                }
            } else {
                p++;
            }
            if (p <= prev) p = prev + 1;
        }
    }
    return out_n;
}

/* ---- Unified Wave 17 Dispatch ---- */

static i32 syn_v2_tokenize(const u8 *d, i32 len, SynLang lang, NoteSynState init_state,
                           SynSpan *out, i32 cap) {
    if (lang == SYN_LANG_MAKEFILE) return syn_tokenize_makefile(d, len, out, cap);
    if (lang == SYN_LANG_TSCN) return syn_tokenize_tscn(d, len, out, cap);
    if (lang == SYN_LANG_LOG) return syn_tokenize_log(d, len, out, cap);
    if (lang == SYN_LANG_OBJ) return syn_tokenize_obj(d, len, out, cap);
    if (lang == SYN_LANG_XML || lang == SYN_LANG_DOT) {
        i32 out_n = 0;
        i32 i = 0;
        if (init_state.mode == SYN_ST_BLOCK_CMT) {
            i = (lang == SYN_LANG_XML)
                    ? syn_scan_delim3(d, len, 0, '-', '-', '>')
                    : syn_scan_delim2(d, len, 0, '*', '/');
            syn_push_span(out, &out_n, cap, 0, i, SYN_COMMENT, len);
            if (i >= len || out_n >= cap) return out_n;
        }
        i32 rem = (lang == SYN_LANG_XML)
                      ? syn_tokenize_xml(d + i, len - i, out + out_n, cap - out_n)
                      : syn_tokenize_dot(d + i, len - i, out + out_n, cap - out_n);
        syn_shift_spans(out + out_n, rem, i);
        return out_n + rem;
    }
    return IDX_NONE;
}

#undef SYN_V2_WLIST
