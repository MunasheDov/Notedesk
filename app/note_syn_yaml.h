#pragma once

/*
 * app/note_syn_yaml.h — YAML & UnityYAML Tokenizer & Unity Extension Routing (Pure C11).
 * Included by app/note_syntax.c after app/note_syntax_v2.h.
 * Zero libc/POSIX headers, zero recursion, Power-of-Ten bounded loops, Win64 stack-safe.
 */

enum {
    SYN_YAML_GUID_LEN      = 32,
    SYN_YAML_MARKER_LEN    = 3,
    SYN_YAML_TAG_MIN_LEN   = 2,
    SYN_YAML_STRIPPED_LEN  = 8,
    SYN_YAML_INF_LEN       = 4,
    SYN_YAML_TAB_INDENT    = 2,
};

#define SYN_UNITY_WLIST(s) { (s), (i32)(sizeof(s) - 1u) }

static b32 syn_shader_verify_tables_sorted(void);

typedef struct {
    const char *key;
    SynLang     lang;
} SynUnityExtEntry;

/* ---- Unity & YAML Extension, Basename & Tag Tables ---- */

static const SynUnityExtEntry kSynUnityExtTable[] = {
    /* Standard YAML (replaces legacy INI fallback) */
    { "yaml", SYN_LANG_YAML },
    { "yml", SYN_LANG_YAML },
    /* UnityYAML serialized assets */
    { "unity", SYN_LANG_UNITY_YAML },
    { "prefab", SYN_LANG_UNITY_YAML },
    { "mat", SYN_LANG_UNITY_YAML },
    { "asset", SYN_LANG_UNITY_YAML },
    { "anim", SYN_LANG_UNITY_YAML },
    { "controller", SYN_LANG_UNITY_YAML },
    { "overridecontroller", SYN_LANG_UNITY_YAML },
    { "meta", SYN_LANG_UNITY_YAML },
    { "lighting", SYN_LANG_UNITY_YAML },
    { "rendertexture", SYN_LANG_UNITY_YAML },
    { "physicmaterial", SYN_LANG_UNITY_YAML },
    { "physicsmaterial2d", SYN_LANG_UNITY_YAML },
    { "guiskin", SYN_LANG_UNITY_YAML },
    { "fontsettings", SYN_LANG_UNITY_YAML },
    { "flare", SYN_LANG_UNITY_YAML },
    { "mixer", SYN_LANG_UNITY_YAML },
    { "playable", SYN_LANG_UNITY_YAML },
    { "signal", SYN_LANG_UNITY_YAML },
    { "terrainlayer", SYN_LANG_UNITY_YAML },
    { "brush", SYN_LANG_UNITY_YAML },
    { "spriteatlas", SYN_LANG_UNITY_YAML },
    { "mask", SYN_LANG_UNITY_YAML },
    { "cubemap", SYN_LANG_UNITY_YAML },
    { "scenetemplate", SYN_LANG_UNITY_YAML },
    { "giparams", SYN_LANG_UNITY_YAML },
    { "preset", SYN_LANG_UNITY_YAML },
    /* Unity ShaderLab / HLSL / Cg / Compute shaders */
    { "shader", SYN_LANG_SHADER },
    { "hlsl", SYN_LANG_SHADER },
    { "hlsli", SYN_LANG_SHADER },
    { "cginc", SYN_LANG_SHADER },
    { "compute", SYN_LANG_SHADER },
    { "cg", SYN_LANG_SHADER },
    { "glslinc", SYN_LANG_SHADER },
    { "raytrace", SYN_LANG_SHADER },
    { "usf", SYN_LANG_SHADER },
    { "ush", SYN_LANG_SHADER },
    /* Unity JSON formats */
    { "asmdef", SYN_LANG_JSON },
    { "asmref", SYN_LANG_JSON },
    { "inputactions", SYN_LANG_JSON },
    { "shadergraph", SYN_LANG_JSON },
    { "shadersubgraph", SYN_LANG_JSON },
    { "vfx", SYN_LANG_JSON },
    { "vfxoperator", SYN_LANG_JSON },
    { "vfxblock", SYN_LANG_JSON },
    { "unitypackage_manifest", SYN_LANG_JSON },
    /* Unity UI Toolkit */
    { "uxml", SYN_LANG_XML },
    { "uss", SYN_LANG_CSS },
};

static const SynUnityExtEntry kSynUnityFileNames[] = {
    { "Editor.log", SYN_LANG_LOG },
    { "Player.log", SYN_LANG_LOG },
    { "Editor-prev.log", SYN_LANG_LOG },
    { "Player-prev.log", SYN_LANG_LOG },
};

static const SynUnityExtEntry kSynUnityTagAliases[] = {
    { "yaml", SYN_LANG_YAML },
    { "yml", SYN_LANG_YAML },
    { "unityyaml", SYN_LANG_UNITY_YAML },
    { "unity-yaml", SYN_LANG_UNITY_YAML },
    { "unity_yaml", SYN_LANG_UNITY_YAML },
    { "unity", SYN_LANG_UNITY_YAML },
    { "shaderlab", SYN_LANG_SHADER },
    { "hlsl", SYN_LANG_SHADER },
    { "cg", SYN_LANG_SHADER },
    { "compute", SYN_LANG_SHADER },
    { "shader", SYN_LANG_SHADER },
    { "cginc", SYN_LANG_SHADER },
    { "hlsli", SYN_LANG_SHADER },
};

static const char kKwYaml[] =
    "FALSE False NO No Null OFF ON Off On TRUE True YES Yes false no null off on true yes ~";

static b32 syn_unity_verify_tables_sorted(void) {
    SynWordList ykw = SYN_UNITY_WLIST(kKwYaml);
    if (!syn_list_is_sorted(ykw)) return 0;
    return syn_shader_verify_tables_sorted();
}

static Str syn_unity_lang_label(SynLang lang) {
    if (lang == SYN_LANG_YAML) return STR("YAML");
    if (lang == SYN_LANG_SHADER) return STR("ShaderLab / HLSL");
    if (lang == SYN_LANG_UNITY_YAML) return STR("UnityYAML");
    return STR_EMPTY;
}

static b32 syn_unity_lookup_list(const SynUnityExtEntry *tab, isize count, Str key, SynLang *out) {
    for (isize i = 0; i < count; ++i) {
        if (str_eq_nocase(key, str_from_cstr(tab[i].key))) {
            if (out) *out = tab[i].lang;
            return 1;
        }
    }
    return 0;
}

static b32 syn_unity_detect_basename(Str base, SynLang *out) {
    return syn_unity_lookup_list(kSynUnityFileNames, (isize)countof(kSynUnityFileNames), base, out);
}

static b32 syn_unity_lookup_ext(Str key, SynLang *out) {
    return syn_unity_lookup_list(kSynUnityExtTable, (isize)countof(kSynUnityExtTable), key, out);
}

static b32 syn_unity_lookup_tag(Str key, SynLang *out) {
    return syn_unity_lookup_list(kSynUnityTagAliases, (isize)countof(kSynUnityTagAliases), key, out);
}

static Str syn_unity_comment_prefix(SynLang lang) {
    if (lang == SYN_LANG_YAML || lang == SYN_LANG_UNITY_YAML) return STR("# ");
    if (lang == SYN_LANG_SHADER) return STR("// ");
    return STR_EMPTY;
}

/* ---- Bounded YAML & UnityYAML Lexer Helpers ---- */

static inline b32 syn_yaml_is_hws(u8 c) {
    return (c == ' ' || c == '\t') ? 1 : 0;
}

static inline b32 syn_yaml_is_flow_punct(u8 c) {
    return (c == '{' || c == '}' || c == '[' || c == ']' || c == ',') ? 1 : 0;
}

static i32 syn_yaml_scan_sq(const u8 *d, i32 le, i32 start) {
    i32 p = start + 1;
    for (i32 s = 0; s < le && p < le; ++s) {
        if (d[p] == '\'') {
            if (p + 1 < le && d[p + 1] == '\'') {
                p += 2;
                continue;
            }
            return p + 1;
        }
        p++;
    }
    return p;
}

static i32 syn_yaml_scan_dq(const u8 *d, i32 le, i32 start) {
    i32 p = start + 1;
    for (i32 s = 0; s < le && p < le; ++s) {
        if (d[p] == '\\' && p + 1 < le) {
            p += 2;
            continue;
        }
        if (d[p] == '"') return p + 1;
        p++;
    }
    return p;
}

static b32 syn_yaml_is_guid32(const u8 *d, i32 le, i32 pos) {
    if (pos + SYN_YAML_GUID_LEN > le) return 0;
    for (i32 k = 0; k < SYN_YAML_GUID_LEN; ++k) {
        if (!ascii_is_xdigit(d[pos + k])) return 0;
    }
    if (pos + SYN_YAML_GUID_LEN < le) {
        u8 nx = d[pos + SYN_YAML_GUID_LEN];
        if (ascii_is_alnum(nx) || nx == '_') return 0;
    }
    return 1;
}

static i32 syn_yaml_find_map_colon(const u8 *d, i32 p, i32 le, i32 *out_key_end) {
    if (p >= le) return IDX_NONE;
    if (d[p] == '"' || d[p] == '\'') {
        i32 qe = (d[p] == '"') ? syn_yaml_scan_dq(d, le, p) : syn_yaml_scan_sq(d, le, p);
        i32 c = qe;
        while (c < le && syn_yaml_is_hws(d[c])) c++;
        if (c < le && d[c] == ':' && (c + 1 == le || syn_yaml_is_hws(d[c + 1]))) {
            if (out_key_end) *out_key_end = qe;
            return c;
        }
        return IDX_NONE;
    }
    if (d[p] == '#' || syn_yaml_is_flow_punct(d[p]) || d[p] == '&' || d[p] == '*' || d[p] == '!') {
        return IDX_NONE;
    }
    for (i32 i = p; i < le; ++i) {
        u8 c = d[i];
        if (c == ':' && (i + 1 == le || syn_yaml_is_hws(d[i + 1]))) {
            i32 ke = i;
            while (ke > p && syn_yaml_is_hws(d[ke - 1])) ke--;
            if (ke > p) {
                if (out_key_end) *out_key_end = ke;
                return i;
            }
            return IDX_NONE;
        }
        if (c == '#' && i > p && syn_yaml_is_hws(d[i - 1])) return IDX_NONE;
        if (c == '{' || c == '}' || c == '[' || c == ']' || c == '"' || c == '\'') return IDX_NONE;
    }
    return IDX_NONE;
}

static i32 syn_yaml_try_number(const u8 *d, i32 le, i32 pos) {
    i32 p = pos;
    if (p < le && (d[p] == '-' || d[p] == '+')) p++;
    if (p < le && d[p] == '.') {
        if (p + SYN_YAML_INF_LEN <= le) {
            Str s = str_make(d + p, SYN_YAML_INF_LEN);
            if (str_eq_nocase(s, STR(".inf")) || str_eq_nocase(s, STR(".nan"))) {
                i32 e = p + SYN_YAML_INF_LEN;
                if (e == le || syn_yaml_is_hws(d[e]) || syn_yaml_is_flow_punct(d[e])) return e;
            }
        }
        return IDX_NONE;
    }
    if (p >= le || !ascii_is_digit(d[p])) return IDX_NONE;
    i32 e = syn_scan_number(d, le, p, 0);
    if (e < le && !syn_yaml_is_hws(d[e]) && !syn_yaml_is_flow_punct(d[e]) && d[e] != '#') {
        return IDX_NONE;
    }
    return e;
}

static void syn_yaml_tokenize_doc_header(const u8 *d, i32 le, i32 len, i32 p, b32 is_unity,
                                         SynSpan *out, i32 *out_n, i32 cap) {
    syn_push_span(out, out_n, cap, p, p + SYN_YAML_MARKER_LEN, SYN_PREPROC, len);
    p += SYN_YAML_MARKER_LEN;
    for (i32 step = 0; step < le && p < le && *out_n < cap; ++step) {
        while (p < le && syn_yaml_is_hws(d[p])) p++;
        if (p >= le) break;
        if (d[p] == '#') {
            syn_push_span(out, out_n, cap, p, le, SYN_COMMENT, len);
            break;
        }
        i32 t0 = p;
        while (p < le && !syn_yaml_is_hws(d[p])) p++;
        if (d[t0] == '!') {
            syn_push_span(out, out_n, cap, t0, p, SYN_TYPE, len);
        } else if (d[t0] == '&') {
            syn_push_span(out, out_n, cap, t0, p, SYN_FUNC, len);
        } else if (is_unity && (p - t0) == SYN_YAML_STRIPPED_LEN &&
                   syn_cmp_word(d + t0, p - t0, "stripped", 0) == 0) {
            syn_push_span(out, out_n, cap, t0, p, SYN_KEYWORD, len);
        }
    }
}

static void syn_yaml_tokenize_value(const u8 *d, i32 le, i32 len, i32 p, b32 is_unity,
                                    SynSpan *out, i32 *out_n, i32 cap) {
    SynWordList ykw = SYN_UNITY_WLIST(kKwYaml);
    i32 flow_depth = 0;
    for (i32 step = 0; step < le && p < le && *out_n < cap; ++step) {
        i32 prev = p;
        u8 c = d[p];
        if (syn_yaml_is_hws(c)) {
            p++;
            continue;
        }
        if (c == '#') {
            syn_push_span(out, out_n, cap, p, le, SYN_COMMENT, len);
            break;
        }
        if (c == '"') {
            i32 e = syn_yaml_scan_dq(d, le, p);
            syn_push_span(out, out_n, cap, p, e, SYN_STRING, len);
            p = e;
        } else if (c == '\'') {
            i32 e = syn_yaml_scan_sq(d, le, p);
            syn_push_span(out, out_n, cap, p, e, SYN_STRING, len);
            p = e;
        } else if (syn_yaml_is_flow_punct(c)) {
            if (c == '{' || c == '[') flow_depth++;
            else if ((c == '}' || c == ']') && flow_depth > 0) flow_depth--;
            syn_push_span(out, out_n, cap, p, p + 1, SYN_PUNCT, len);
            p++;
        } else if (c == ':') {
            syn_push_span(out, out_n, cap, p, p + 1, SYN_PUNCT, len);
            p++;
        } else if ((c == '&' || c == '*' || c == '!') && p + 1 < le && !syn_yaml_is_hws(d[p + 1])) {
            i32 t0 = p++;
            while (p < le && !syn_yaml_is_hws(d[p]) && !syn_yaml_is_flow_punct(d[p])) p++;
            syn_push_span(out, out_n, cap, t0, p, SYN_TYPE, len);
        } else if (is_unity && ascii_is_xdigit(c) && syn_yaml_is_guid32(d, le, p)) {
            syn_push_span(out, out_n, cap, p, p + SYN_YAML_GUID_LEN, SYN_STRING, len);
            p += SYN_YAML_GUID_LEN;
        } else {
            i32 ne = syn_yaml_try_number(d, le, p);
            if (ne > p) {
                syn_push_span(out, out_n, cap, p, ne, SYN_NUMBER, len);
                p = ne;
            } else {
                i32 w0 = p;
                while (p < le && !syn_yaml_is_hws(d[p]) && !syn_yaml_is_flow_punct(d[p]) &&
                       d[p] != ':' && d[p] != '#') {
                    p++;
                }
                i32 wlen = p - w0;
                if (wlen > 0) {
                    if (flow_depth > 0 && p < le && d[p] == ':' &&
                        (p + 1 == le || syn_yaml_is_hws(d[p + 1]) || syn_yaml_is_flow_punct(d[p + 1]))) {
                        syn_push_span(out, out_n, cap, w0, p, SYN_FUNC, len);
                    } else if (syn_wlist_contains(ykw, d + w0, wlen, 0)) {
                        syn_push_span(out, out_n, cap, w0, p, SYN_KEYWORD, len);
                    }
                }
            }
        }
        if (p <= prev) p = prev + 1;
    }
}

static b32 syn_yaml_is_block_scalar_hdr(const u8 *d, i32 le, i32 p, i32 *out_ind_end) {
    if (p >= le || (d[p] != '|' && d[p] != '>')) return 0;
    i32 q = p + 1;
    if (q < le && (d[q] == '-' || d[q] == '+')) q++;
    if (q < le && d[q] >= '1' && d[q] <= '9') q++;
    if (q < le && (d[q] == '-' || d[q] == '+')) q++;
    i32 end_ind = q;
    while (q < le && syn_yaml_is_hws(d[q])) q++;
    if (q < le && d[q] != '#') return 0;
    if (out_ind_end) *out_ind_end = end_ind;
    return 1;
}

static i32 syn_tokenize_yaml_ex(const u8 *d, i32 len, SynLang lang, NoteSynState init_state,
                                SynSpan *out, i32 cap) {
    if (!d || len <= 0 || !out || cap <= 0) return 0;
    b32 is_unity = (lang == SYN_LANG_UNITY_YAML) ? 1 : 0;
    b32 in_block = (init_state.mode == SYN_ST_YAML_BLOCK) ? 1 : 0;
    i32 block_min_ind = (in_block && init_state.depth > 0u) ? ((i32)init_state.depth - 1) : 0;
    i32 out_n = 0;
    i32 pos = 0;

    for (i32 line_iter = 0; line_iter < len && pos < len && out_n < cap; ++line_iter) {
        i32 ls = 0;
        i32 le = 0;
        syn_next_line(d, len, &pos, &ls, &le);

        i32 p = ls;
        i32 ind = 0;
        while (p < le && syn_yaml_is_hws(d[p])) {
            ind += (d[p] == '\t') ? SYN_YAML_TAB_INDENT : 1;
            p++;
        }
        if (p >= le) continue;

        if (in_block) {
            if (ind >= block_min_ind) {
                syn_push_span(out, &out_n, cap, p, le, SYN_STRING, len);
                continue;
            }
            in_block = 0;
        }

        if (d[p] == '#') {
            syn_push_span(out, &out_n, cap, p, le, SYN_COMMENT, len);
            continue;
        }

        if (ind == 0 && d[p] == '%') {
            i32 ce = p;
            while (ce < le && !(d[ce] == '#' && ce > p && syn_yaml_is_hws(d[ce - 1]))) ce++;
            syn_push_span(out, &out_n, cap, p, ce, SYN_PREPROC, len);
            if (ce < le) syn_push_span(out, &out_n, cap, ce, le, SYN_COMMENT, len);
            continue;
        }

        if (ind == 0 && p + SYN_YAML_MARKER_LEN <= le &&
            ((d[p] == '-' && d[p + 1] == '-' && d[p + 2] == '-') ||
             (d[p] == '.' && d[p + 1] == '.' && d[p + 2] == '.')) &&
            (p + SYN_YAML_MARKER_LEN == le || syn_yaml_is_hws(d[p + SYN_YAML_MARKER_LEN]))) {
            if (d[p] == '-') {
                syn_yaml_tokenize_doc_header(d, le, len, p, is_unity, out, &out_n, cap);
            } else {
                syn_push_span(out, &out_n, cap, p, p + SYN_YAML_MARKER_LEN, SYN_PREPROC, len);
            }
            continue;
        }

        if (d[p] == '-' && (p + 1 == le || syn_yaml_is_hws(d[p + 1]))) {
            syn_push_span(out, &out_n, cap, p, p + 1, SYN_PUNCT, len);
            p++;
            while (p < le && syn_yaml_is_hws(d[p])) p++;
            if (p >= le) continue;
        }

        i32 key_end = IDX_NONE;
        i32 colon = syn_yaml_find_map_colon(d, p, le, &key_end);
        if (colon != IDX_NONE && key_end > p) {
            i32 v = colon + 1;
            while (v < le && syn_yaml_is_hws(d[v])) v++;
            b32 is_unity_cls = (is_unity && ind == 0 && v >= le && d[p] != '"' && d[p] != '\'') ? 1 : 0;
            syn_push_span(out, &out_n, cap, p, key_end, is_unity_cls ? SYN_TYPE : SYN_FUNC, len);
            syn_push_span(out, &out_n, cap, colon, colon + 1, SYN_PUNCT, len);
            p = v;
        }

        if (p < le) {
            i32 blk_end = IDX_NONE;
            if (syn_yaml_is_block_scalar_hdr(d, le, p, &blk_end)) {
                syn_push_span(out, &out_n, cap, p, blk_end, SYN_PREPROC, len);
                i32 cmt = blk_end;
                while (cmt < le && syn_yaml_is_hws(d[cmt])) cmt++;
                if (cmt < le && d[cmt] == '#') {
                    syn_push_span(out, &out_n, cap, cmt, le, SYN_COMMENT, len);
                }
                in_block = 1;
                block_min_ind = ind + 1;
            } else {
                syn_yaml_tokenize_value(d, le, len, p, is_unity, out, &out_n, cap);
            }
        }
    }

    return out_n;
}
