#pragma once

/*
 * app/note_links_ext.h — Pure Link Classification, Scheme Validation, Line/Col & #L123
 *                        Parsing, Native Codec Support Check, and Heading Anchor Search.
 *
 * Included by app/note_links.h. Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

typedef u8 NoteLinkKind;
enum {
    NLK_KIND_NONE   = 0,
    NLK_KIND_WEB    = 1,
    NLK_KIND_URI    = 2,
    NLK_KIND_ANCHOR = 3,
    NLK_KIND_FILE   = 4,
    NLK_KIND_HELP   = 5,
    NLK_KIND_PLUMB  = 6,
};

enum {
    NLK_CACHE_SLOTS          = 16,
    NLK_STAT_CACHE_SLOTS     = 32,
    NLK_APP_CACHE_SLOTS      = 16,
    NLK_APP_NAME_CAP         = 64,
    NLK_APP_KEY_CAP          = 48,
    NLK_READ_MAX_BYTES       = 256 * 1024,
    NLK_BIN_SAMPLE_BYTES     = 4096,
    NLK_BIN_CTRL_LIMIT       = 0x20,
    NLK_BIN_DEL              = 0x7F,
    NLK_BIN_CTRL_DIV         = 10,
    NLK_KILO_BIN             = 1024,
    NLK_MEGA_BIN             = 1024 * 1024,
    NLK_GIGA_BIN             = 1024 * 1024 * 1024,
    NLK_DEC_TENTHS           = 10,
    NLK_DEC_HUNDRED          = 100,
    NLK_DEC_KILO             = 1000,
    NLK_SIZE_BUF_CAP         = 32,
    NLK_HTTP_LEN             = 7,
    NLK_HTTPS_LEN            = 8,
    NLK_WWW_PFX_LEN          = 4,
    NLK_WWW_MIN_LEN          = 7,
    NLK_WWW_TLD_MIN          = 2,
    NLK_FILE_SCHEME_LEN      = 7,
    NLK_HELP_SCHEME_LEN      = 7,
    NLK_EPUB_SCHEME_LEN      = 7,
    NLK_PCT_STEP             = 2,
    NLK_PCT_SHIFT            = 4,
    NLK_SCHEME_MIN_LEN       = 2,
    NLK_SCHEME_MAX_LEN       = 16,
    NLK_SCHEME_SL_LEN        = 3,
    NLK_DRIVE_PFX_LEN        = 3,
    NLK_URL_TIP_MAX          = 112,
    NLK_EXT_MAX_LEN          = 12,
    NLK_STEM_SHORT_MAX       = 2,
    NLK_MD_MIN_LEN           = 5,
    NLK_DOTDOT_LEN           = 3,
    NLK_PATH_SEGS_MAX        = 128,
    NLK_ULINE_OFF_Y          = 2,
    NLK_STAT_TRY_MAX         = 3,
    NLK_HEAD_MAX_LEVEL       = 6,
    NLK_MD_MAX_INDENT        = 3,
    NLK_FENCE_MIN_LEN        = 3,
    NLK_SLUG_CAP             = 256,
    NLK_ANCHOR_SCAN_MAX      = 16384,
    NLK_UNITY_GUID_LEN       = 32,
    NLK_UNITY_GUID_KEY_LEN   = 5,
};

typedef struct {
    i32          byte_s;
    i32          byte_e;
    Str          target;
    b32          is_url;
    NoteLinkKind kind;
    b32          is_md_syntax;
} NoteLinkSpan;

static const char *const kNlkUnsupExts[] = {
    ".pdf", ".zip", ".tar", ".gz", ".bz2", ".xz", ".7z", ".rar",
    ".mp3", ".mp4", ".mkv", ".avi", ".mov", ".webm", ".wav", ".flac", ".ogg",
    ".exe", ".dll", ".so", ".dylib", ".o", ".a", ".obj", ".bin",
    ".ttf", ".otf", ".woff", ".woff2", ".ico",
    ".xls", ".ppt", ".pptx",
};

static const char *const kNlkBadSchemes[] = {
    "javascript", "vbscript", "data", "jscript", "livescript", "blob",
};

static const char *const kNlkOpaqueSchemes[] = {
    "mailto", "tel", "magnet", "sms", "geo", "sip", "sips",
    "news", "urn", "xmpp", "skype", "callto", "facetime", "ms-settings",
};

static const char *const kNlkLatexHeadings[] = {
    "part", "chapter", "section", "subsection", "subsubsection", "paragraph", "subparagraph",
};

/* ---- Low-Level String, Scheme, URL & Anchor Classification Helpers ---- */

static inline b32 nlk_is_sep(u8 c) { return (c == '/' || c == '\\') ? 1 : 0; }

static inline b32 nlk_is_file_uri(Str s) {
    return (str_starts_with_nocase(s, STR("file://")) && s.len > NLK_FILE_SCHEME_LEN) ? 1 : 0;
}

static inline b32 nlk_is_drive_pfx(Str s) {
    return (s.len >= NLK_DRIVE_PFX_LEN && ascii_is_alpha(s.data[0]) &&
            s.data[1] == ':' && nlk_is_sep(s.data[2])) ? 1 : 0;
}

static inline b32 nlk_is_abs_path(Str s) {
    return (s.len > 0 && (nlk_is_sep(s.data[0]) || nlk_is_drive_pfx(s))) ? 1 : 0;
}

static inline b32 nlk_is_http_url(Str s) {
    if (str_starts_with_nocase(s, STR("https://"))) return (s.len > NLK_HTTPS_LEN) ? 1 : 0;
    if (str_starts_with_nocase(s, STR("http://"))) return (s.len > NLK_HTTP_LEN) ? 1 : 0;
    return 0;
}

static b32 nlk_has_no_ctrl_or_space(Str s) {
    if (!s.data || s.len <= 0 || s.len > STR_URL_MAX_LEN) return 0;
    for (isize i = 0; i < s.len; ++i) {
        if (s.data[i] <= (u8)ASCII_SPACE || s.data[i] == (u8)NLK_BIN_DEL) return 0;
    }
    return 1;
}

static b32 nlk_is_bare_www(Str s) {
    if (!s.data || s.len < NLK_WWW_MIN_LEN || !str_starts_with_nocase(s, STR("www."))) return 0;
    if (!nlk_has_no_ctrl_or_space(s)) return 0;
    isize host_e = NLK_WWW_PFX_LEN;
    while (host_e < s.len && s.data[host_e] != '/' && s.data[host_e] != '?' &&
           s.data[host_e] != '#' && s.data[host_e] != ':') {
        host_e++;
    }
    if (host_e <= NLK_WWW_PFX_LEN) return 0;
    isize last_dot = IDX_NONE;
    isize lbl_len = 0;
    for (isize i = NLK_WWW_PFX_LEN; i < host_e; ++i) {
        u8 ch = s.data[i];
        if (ch == '.') {
            if (lbl_len == 0 || s.data[i - 1] == '-') return 0;
            last_dot = i;
            lbl_len = 0;
        } else if (ascii_is_alnum(ch) || ch == '-') {
            if (lbl_len == 0 && ch == '-') return 0;
            lbl_len++;
        } else {
            return 0;
        }
    }
    if (last_dot == IDX_NONE || lbl_len < NLK_WWW_TLD_MIN || s.data[host_e - 1] == '-') return 0;
    for (isize i = last_dot + 1; i < host_e; ++i) {
        if (!ascii_is_alpha(s.data[i])) return 0;
    }
    return 1;
}

static inline b32 nlk_is_web_url(Str s) {
    return (nlk_is_http_url(s) || nlk_is_bare_www(s)) ? 1 : 0;
}

static inline b32 nlk_is_settings_uri(Str s) {
    return (str_starts_with_nocase(s, STR("settings:")) && nlk_has_no_ctrl_or_space(s)) ? 1 : 0;
}

static inline b32 nlk_is_help_uri(Str s) {
    if (nlk_is_settings_uri(s)) return 1;
    return (str_starts_with_nocase(s, STR("help://")) && s.len > NLK_HELP_SCHEME_LEN &&
            nlk_has_no_ctrl_or_space(s)) ? 1 : 0;
}

static inline b32 nlk_is_epub_uri(Str s) {
    return (str_starts_with_nocase(s, STR("epub://")) && s.len > NLK_EPUB_SCHEME_LEN &&
            nlk_has_no_ctrl_or_space(s)) ? 1 : 0;
}

static b32 nlk_in_backtick_span(Str line, isize col) {
    if (!line.data || col < 0 || col >= line.len) return 0;
    b32 inside = 0;
    for (isize i = 0; i < line.len; ++i) {
        if (line.data[i] == '`') {
            if (i == col) return 1;
            inside = !inside;
        } else if (i == col) {
            return inside;
        }
    }
    return 0;
}

static isize nlk_scheme_colon(Str s) {
    if (!s.data || s.len < NLK_SCHEME_MIN_LEN + 1 || !ascii_is_alpha(s.data[0])) return IDX_NONE;
    isize i = 1;
    while (i < s.len && i <= NLK_SCHEME_MAX_LEN &&
           (ascii_is_alnum(s.data[i]) || s.data[i] == '+' || s.data[i] == '-' || s.data[i] == '.')) {
        i++;
    }
    return (i >= NLK_SCHEME_MIN_LEN && i <= NLK_SCHEME_MAX_LEN && i < s.len && s.data[i] == ':') ? i : IDX_NONE;
}

static b32 nlk_str_in_list_nocase(Str s, const char *const *list, isize count) {
    for (isize i = 0; i < count; ++i) {
        if (str_eq_nocase(s, str_from_cstr(list[i]))) return 1;
    }
    return 0;
}

static b32 nlk_is_dangerous_scheme(Str s) {
    isize col = nlk_scheme_colon(s);
    if (col == IDX_NONE) return 0;
    return nlk_str_in_list_nocase(str_slice(s, 0, col), kNlkBadSchemes, countof(kNlkBadSchemes));
}

static b32 nlk_is_safe_os_uri(Str s) {
    if (nlk_is_http_url(s) || nlk_is_file_uri(s) || nlk_is_help_uri(s) || nlk_is_epub_uri(s) ||
        !nlk_has_no_ctrl_or_space(s)) {
        return 0;
    }
    isize col = nlk_scheme_colon(s);
    if (col == IDX_NONE || col + 1 >= s.len) return 0;
    Str sch = str_slice(s, 0, col);
    if (nlk_str_in_list_nocase(sch, kNlkBadSchemes, countof(kNlkBadSchemes))) return 0;
    if (col + NLK_SCHEME_SL_LEN < s.len && s.data[col + 1] == '/' && s.data[col + 2] == '/') return 1;
    return nlk_str_in_list_nocase(sch, kNlkOpaqueSchemes, countof(kNlkOpaqueSchemes));
}

static b32 nlk_is_anchor_target(Str s) {
    if (!s.data || s.len < 2 || s.data[0] != '#' || s.data[1] == '#') return 0;
    b32 has_body = 0;
    for (isize i = 1; i < s.len; ++i) {
        u8 ch = s.data[i];
        if (ch <= (u8)ASCII_SPACE || ch == (u8)NLK_BIN_DEL || ch == '#') return 0;
        if (ascii_is_alnum(ch) || ch >= (u8)UTF8_ASCII_LIMIT) has_body = 1;
        else if (ch != '-' && ch != '_' && ch != '.' && ch != ':') return 0;
    }
    return has_body;
}

static NoteLinkKind nlk_classify_target(Str s) {
    if (s.len <= 0 || nlk_is_dangerous_scheme(s)) return NLK_KIND_NONE;
    if (nlk_is_web_url(s)) return NLK_KIND_WEB;
    if (nlk_is_file_uri(s)) return NLK_KIND_FILE;
    if (nlk_is_help_uri(s)) return NLK_KIND_HELP;
    if (nlk_is_epub_uri(s)) return NLK_KIND_ANCHOR;
    if (nlk_is_safe_os_uri(s)) return NLK_KIND_URI;
    if (nlk_is_anchor_target(s)) return NLK_KIND_ANCHOR;
    return NLK_KIND_FILE;
}

static void nlk_sb_trunc(StrBuf *sb, Str s, isize max_len) {
    if (s.len > max_len) {
        isize cut = max_len;
        while (cut > 0 && (s.data[cut] & UTF8_CONT_MASK) == UTF8_CONT_TAG) cut--;
        sb_fmt(sb, "%.*s...", (i32)cut, s.cdata);
    } else {
        sb_str(sb, s);
    }
}

static b32 nlk_format_help_tooltip(Str s, b32 direct_click, char *out, isize cap) {
    StrBuf sb = sb_from_buf(out, cap);
    nlk_sb_trunc(&sb, s, NLK_URL_TIP_MAX);
    const char *act = direct_click ? "Click" : "Ctrl+Click";
    if (nlk_is_settings_uri(s)) {
        Str tail = str_slice(s, (isize)sizeof("settings:") - 1, s.len);
        const char *dst = str_eq_nocase(tail, STR("diagnostics")) ? "Diagnostics" : "Settings";
        sb_fmt(&sb, " \xC2\xB7 %s to open %s", act, dst);
    } else {
        sb_fmt(&sb, " \xC2\xB7 %s to open Help", act);
    }
    return sb.len > 0;
}

static inline b32 nlk_set_span(NoteLinkSpan *out, isize s, isize e, Str target,
                               NoteLinkKind kind, b32 is_md_syntax) {
    if (out) {
        out->byte_s = (i32)s;
        out->byte_e = (i32)e;
        out->target = target;
        out->kind = kind;
        out->is_url = (kind == NLK_KIND_WEB || kind == NLK_KIND_URI || kind == NLK_KIND_HELP) ? 1 : 0;
        out->is_md_syntax = is_md_syntax;
    }
    return 1;
}

static b32 nlk_default_app_key(NoteLinkKind kind, Str target, char *out_key, isize cap) {
    if (!out_key || cap <= 2) return 0;
    out_key[0] = 0;
    if (kind == NLK_KIND_WEB) {
        cstr_copy_cstr(out_key, cap,
                       str_starts_with_nocase(target, STR("http://")) ? "http://" : "https://");
        return 1;
    }
    if (kind == NLK_KIND_URI) {
        isize col = nlk_scheme_colon(target);
        if (col == IDX_NONE || col + NLK_DRIVE_PFX_LEN >= cap) return 0;
        for (isize i = 0; i < col; ++i) out_key[i] = (char)ascii_lower(target.data[i]);
        out_key[col] = ':';
        out_key[col + 1] = 0;
        return 1;
    }
    if (kind == NLK_KIND_FILE && target.len > 0) {
        isize dot = IDX_NONE;
        for (isize i = target.len - 1; i >= 0; --i) {
            u8 ch = target.data[i];
            if (nlk_is_sep(ch)) break;
            if (ch == '.') {
                dot = i;
                break;
            }
        }
        if (dot < 0 || dot + 1 >= target.len) return 0;
        Str ext = str_slice(target, dot, target.len);
        if (ext.len <= 1 || ext.len > NLK_EXT_MAX_LEN || ext.len + 1 >= cap) return 0;
        for (isize i = 0; i < ext.len; ++i) out_key[i] = (char)ascii_lower(ext.data[i]);
        out_key[ext.len] = 0;
        return 1;
    }
    return 0;
}

/* ---- Shared Markdown [label](dest) Parser ---- */

static b32 nlk_parse_md_link_at(Str line, isize pos, Str *out_label, Str *out_dest, isize *out_rp) {
    if (!line.data || pos < 0 || pos >= line.len || line.data[pos] != '[') return 0;
    isize rb = IDX_NONE;
    for (isize k = pos + 1; k < line.len && rb == IDX_NONE; ++k) {
        if (line.data[k] == '\\' && k + 1 < line.len) k++;
        else if (line.data[k] == '[') return 0;
        else if (line.data[k] == ']') rb = k;
    }
    if (rb == IDX_NONE || rb + 2 >= line.len || line.data[rb + 1] != '(') return 0;
    isize p = rb + 2;
    while (p < line.len && (line.data[p] == ' ' || line.data[p] == '\t')) p++;
    if (p >= line.len) return 0;

    Str dest = STR_EMPTY;
    isize rp = IDX_NONE;
    if (line.data[p] == '<') {
        isize gt = IDX_NONE;
        for (isize k = p + 1; k < line.len && gt == IDX_NONE; ++k) {
            if (line.data[k] == '<') return 0;
            if (line.data[k] == '>') gt = k;
        }
        if (gt == IDX_NONE || gt <= p + 1) return 0;
        dest = str_slice(line, p + 1, gt);
        for (isize k = gt + 1; k < line.len && rp == IDX_NONE; ++k) {
            if (line.data[k] == ')') rp = k;
        }
    } else {
        i32 depth = 0;
        isize d_end = p;
        while (d_end < line.len) {
            u8 ch = line.data[d_end];
            if (ch == ' ' || ch == '\t') break;
            if (ch == '(') depth++;
            else if (ch == ')') {
                if (depth == 0) {
                    rp = d_end;
                    break;
                }
                depth--;
            }
            d_end++;
        }
        if (d_end <= p) return 0;
        dest = str_slice(line, p, d_end);
        for (isize k = d_end; k < line.len && rp == IDX_NONE; ++k) {
            if (line.data[k] == ')') rp = k;
        }
    }
    if (rp == IDX_NONE || dest.len <= 0) return 0;
    if (out_label) *out_label = str_slice(line, pos + 1, rb);
    if (out_dest) *out_dest = dest;
    if (out_rp) *out_rp = rp;
    return 1;
}

static b32 nlk_is_unity_hex32(Str s) {
    if (!s.data || s.len != NLK_UNITY_GUID_LEN) return 0;
    for (isize i = 0; i < NLK_UNITY_GUID_LEN; ++i) {
        if (!ascii_is_xdigit(s.data[i])) return 0;
    }
    return 1;
}

static b32 nlk_find_unity_ref_at_col(Str line, i32 byte_col, NoteLinkSpan *out) {
    if (!line.data || byte_col < 0 || (isize)byte_col >= line.len) return 0;
    isize ob = IDX_NONE;
    for (isize i = (isize)byte_col; i >= 0; --i) {
        if (line.data[i] == '}' && i < (isize)byte_col) break;
        if (line.data[i] == '{') {
            ob = i;
            break;
        }
    }
    if (ob >= 0) {
        isize cb = IDX_NONE;
        for (isize i = ob + 1; i < line.len; ++i) {
            if (line.data[i] == '{') break;
            if (line.data[i] == '}') {
                cb = i;
                break;
            }
        }
        if (cb > ob && (isize)byte_col >= ob && (isize)byte_col <= cb) {
            Str span = str_slice(line, ob, cb + 1);
            b32 has_fid = (str_find(span, STR("fileID:")) >= 0) ? 1 : 0;
            b32 has_guid = (str_find(span, STR("guid:")) >= 0) ? 1 : 0;
            if (has_guid || (has_fid && str_find(span, STR("{fileID: 0}")) < 0)) {
                return nlk_set_span(out, ob, cb + 1, span, NLK_KIND_PLUMB, 1);
            }
        }
    }
    isize gp = str_find(line, STR("guid:"));
    if (gp >= 0) {
        isize v = gp + NLK_UNITY_GUID_KEY_LEN;
        while (v < line.len && (line.data[v] == ' ' || line.data[v] == '\t')) v++;
        if (v + NLK_UNITY_GUID_LEN <= line.len && (isize)byte_col >= gp &&
            (isize)byte_col < v + NLK_UNITY_GUID_LEN &&
            nlk_is_unity_hex32(str_slice(line, v, v + NLK_UNITY_GUID_LEN))) {
            return nlk_set_span(out, gp, v + NLK_UNITY_GUID_LEN,
                                str_slice(line, gp, v + NLK_UNITY_GUID_LEN), NLK_KIND_PLUMB, 1);
        }
    }
    return 0;
}

static b32 nlk_find_md_link_at_col(Str line, i32 byte_col, NoteLinkSpan *out) {
    if (!line.data || line.len < NLK_MD_MIN_LEN) return 0;
    for (isize i = 0; i < line.len; ++i) {
        if (line.data[i] == '\\' && i + 1 < line.len) {
            i++;
            continue;
        }
        if (line.data[i] != '[') continue;
        isize start = (i > 0 && line.data[i - 1] == '!') ? (i - 1) : i;
        Str dest = STR_EMPTY;
        isize rp = IDX_NONE;
        if (!nlk_parse_md_link_at(line, i, 0, &dest, &rp)) continue;
        if ((isize)byte_col >= start && (isize)byte_col <= rp) {
            NoteLinkKind kind = nlk_classify_target(dest);
            if (kind == NLK_KIND_NONE) return 0;
            return nlk_set_span(out, start, rp + 1, dest, kind, 1);
        }
        i = rp;
    }
    return nlk_find_unity_ref_at_col(line, byte_col, out);
}

/* ---- Path Leaf, :line[:col] & #L123 Suffix Parsing + Native Codec Support ---- */

static inline isize nlk_last_sep(Str s) {
    for (isize i = s.len - 1; i >= 0; --i) {
        if (nlk_is_sep(s.data[i])) return i;
    }
    return IDX_NONE;
}

static b32 nlk_parse_pos_int(Str s, i64 *out) {
    if (!s.data || s.len <= 0) return 0;
    for (isize i = 0; i < s.len; ++i) {
        if (!ascii_is_digit(s.data[i])) return 0;
    }
    i64 val = 0;
    if (!str_parse_i64(s, &val) || val <= 0) return 0;
    if (out) *out = val;
    return 1;
}

static inline b32 nlk_colon_is_drive(Str s, isize idx) {
    return ((idx == 1 && ascii_is_alpha(s.data[0])) ||
            (idx >= 2 && s.data[idx - 2] == '/' && ascii_is_alpha(s.data[idx - 1]))) ? 1 : 0;
}

static isize nlk_rfind_leaf_char(Str s, isize from, u8 target) {
    for (isize i = from; i >= 0; --i) {
        if (s.data[i] == target) return i;
        if (nlk_is_sep(s.data[i])) break;
    }
    return IDX_NONE;
}

static b32 nlk_parse_hash_line(Str frag, i64 *out_line, i32 *out_col) {
    if (frag.len < 2 || (frag.data[0] != 'L' && frag.data[0] != 'l') || !ascii_is_digit(frag.data[1])) return 0;
    isize p = 1;
    while (p < frag.len && ascii_is_digit(frag.data[p])) p++;
    i64 ln = 0;
    if (!nlk_parse_pos_int(str_slice(frag, 1, p), &ln)) return 0;
    i32 col = 0;
    if (p < frag.len) {
        if (frag.data[p] == ':' || frag.data[p] == 'C' || frag.data[p] == 'c') {
            isize c0 = p + 1;
            isize c1 = c0;
            while (c1 < frag.len && ascii_is_digit(frag.data[c1])) c1++;
            i64 cn = 0;
            if (c1 == c0 || !nlk_parse_pos_int(str_slice(frag, c0, c1), &cn)) return 0;
            col = (i32)i64_clamp(1, cn, (i64)I32_MAX);
            p = c1;
        }
        if (p < frag.len) {
            if (frag.data[p] != '-' || p + 2 >= frag.len ||
                (frag.data[p + 1] != 'L' && frag.data[p + 1] != 'l')) return 0;
            if (!nlk_parse_pos_int(str_slice(frag, p + 2, frag.len), 0)) return 0;
        }
    }
    if (out_line) *out_line = ln;
    if (out_col) *out_col = col;
    return 1;
}

static b32 nlk_parse_paren_line_col(Str raw, Str *out_base, i64 *out_line, i32 *out_col) {
    if (raw.len < NLK_DRIVE_PFX_LEN || raw.data[raw.len - 1] != ')') return 0;
    isize lp = nlk_rfind_leaf_char(raw, raw.len - 2, '(');
    if (lp <= 0) return 0;
    Str inner = str_slice(raw, lp + 1, raw.len - 1);
    isize comma = str_find(inner, STR(","));
    i64 ln = 0;
    i32 col = 0;
    if (comma > 0) {
        i64 cn = 0;
        if (!nlk_parse_pos_int(str_slice(inner, 0, comma), &ln) ||
            !nlk_parse_pos_int(str_slice(inner, comma + 1, inner.len), &cn)) {
            return 0;
        }
        col = (i32)i64_clamp(1, cn, (i64)I32_MAX);
    } else if (!nlk_parse_pos_int(inner, &ln)) {
        return 0;
    }
    if (out_base) *out_base = str_slice(raw, 0, lp);
    if (out_line) *out_line = ln;
    if (out_col) *out_col = col;
    return 1;
}

static void nlk_split_line_col(Str raw, Str *out_base, i64 *out_line, i32 *out_col) {
    Str base = raw;
    i64 line = 0;
    i32 col = 0;
    isize hi = nlk_rfind_leaf_char(raw, raw.len - 1, '#');
    if (hi > 0 && nlk_parse_hash_line(str_slice(raw, hi + 1, raw.len), &line, &col)) {
        base = str_slice(raw, 0, hi);
    } else if (nlk_parse_paren_line_col(raw, &base, &line, &col)) {
        /* Matched Unity / C# compiler path(line,col) or path(line) */
    } else {
        isize c1 = nlk_rfind_leaf_char(raw, raw.len - 1, ':');
        i64 n1 = 0;
        if (c1 > 0 && !nlk_colon_is_drive(raw, c1) && nlk_parse_pos_int(str_slice(raw, c1 + 1, raw.len), &n1)) {
            isize c0 = nlk_rfind_leaf_char(raw, c1 - 1, ':');
            i64 n0 = 0;
            if (c0 > 0 && !nlk_colon_is_drive(raw, c0) && nlk_parse_pos_int(str_slice(raw, c0 + 1, c1), &n0)) {
                base = str_slice(raw, 0, c0);
                line = n0;
                col = (i32)i64_clamp(1, n1, (i64)I32_MAX);
            } else {
                base = str_slice(raw, 0, c1);
                line = n1;
            }
        }
    }
    if (out_base) *out_base = base;
    if (out_line) *out_line = line;
    if (out_col) *out_col = col;
}

static b32 nlk_ext_in_list(Str path, const char *const *exts, isize count) {
    for (isize i = 0; i < count; ++i) {
        if (str_ends_with_nocase(path, str_from_cstr(exts[i]))) return 1;
    }
    return 0;
}

static b32 note_links_is_supported_file(const char *path, b32 is_binary) {
    if (!path || !path[0]) return 0;
    if (note_codec_has_readable_ext(path)) return 1;
    if (is_binary || note_path_is_image(path)) return 0;
    Str p = str_from_cstr(path);
    if (syn_detect_lang_by_path(p, STR_EMPTY) != SYN_LANG_PLAIN) return 1;
    return nlk_ext_in_list(p, kNlkUnsupExts, countof(kNlkUnsupExts)) ? 0 : 1;
}

static b32 nlk_has_known_file_ext(Str path) {
    if (!path.data || path.len < NLK_DRIVE_PFX_LEN) return 0;
    if (syn_detect_lang_by_path(path, STR_EMPTY) != SYN_LANG_PLAIN) return 1;
    if (path.len < PATH_CAP) {
        ArenaTemp scratch = scratch_begin(0, 0);
        b32 has_codec = note_codec_has_readable_ext(str_to_cstr(scratch.arena, path));
        scratch_end(scratch);
        if (has_codec) return 1;
    }
    if (nlk_ext_in_list(path, kNlkUnsupExts, countof(kNlkUnsupExts))) return 1;
    static const char *const kKnownExts[] = {
        ".png", ".jpg", ".jpeg", ".bmp", ".gif", ".webp", ".svg",
        ".txt", ".log", ".xml", ".yaml", ".yml", ".env", ".lock", ".cmake", ".mk",
    };
    return nlk_ext_in_list(path, kKnownExts, countof(kKnownExts));
}

static b32 nlk_has_plausible_ext(Str seg) {
    isize dot = IDX_NONE;
    for (isize i = seg.len - 1; i > 0 && dot == IDX_NONE; --i) {
        if (seg.data[i] == '.') dot = i;
    }
    if (dot <= 0 || dot + 1 >= seg.len) return 0;
    isize ext_len = seg.len - (dot + 1);
    if (ext_len < 1 || ext_len > NLK_EXT_MAX_LEN) return 0;
    b32 ext_alpha = 0;
    for (isize i = dot + 1; i < seg.len; ++i) {
        if (!ascii_is_alnum(seg.data[i])) return 0;
        if (ascii_is_alpha(seg.data[i])) ext_alpha = 1;
    }
    if (!ext_alpha) return 0;
    for (isize i = 0; i < dot; ++i) {
        if (ascii_is_alpha(seg.data[i]) || seg.data[i] == '_') return 1;
    }
    return 0;
}

static b32 nlk_path_chars_valid(Str s) {
    if (!s.data || s.len <= 0) return 0;
    b32 has_alnum = 0;
    for (isize i = 0; i < s.len; ++i) {
        u8 ch = s.data[i];
        if (ch < (u8)NLK_BIN_CTRL_LIMIT || ch == (u8)NLK_BIN_DEL || ch == '"' || ch == '\'' ||
            ch == '`' || ch == '<' || ch == '>' || ch == '|' || ch == '*' || ch == '?') return 0;
        if (ascii_is_alnum(ch)) has_alnum = 1;
    }
    return has_alnum;
}

/* ---- Document Heading Extraction, Slugification & Internal Anchor Search ---- */

static Str nlk_trim_trailing_marker(Str s, u8 marker) {
    s = str_trim(s);
    isize e = s.len;
    while (e > 0 && s.data[e - 1] == marker) e--;
    if (e < s.len && e > 0 && (s.data[e - 1] == ' ' || s.data[e - 1] == '\t')) {
        s = str_trim(str_slice(s, 0, e));
    }
    return s;
}

static Str nlk_extract_latex_heading(Str line) {
    isize p = 0;
    while (p < line.len && (line.data[p] == ' ' || line.data[p] == '\t')) p++;
    if (p >= line.len || line.data[p] != '\\') return STR_EMPTY;
    isize c0 = ++p;
    while (p < line.len && ascii_is_alpha(line.data[p])) p++;
    if (!nlk_str_in_list_nocase(str_slice(line, c0, p), kNlkLatexHeadings, countof(kNlkLatexHeadings))) {
        return STR_EMPTY;
    }
    if (p < line.len && line.data[p] == '*') p++;
    while (p < line.len && (line.data[p] == ' ' || line.data[p] == '\t')) p++;
    if (p < line.len && line.data[p] == '[') {
        p++;
        while (p < line.len && line.data[p] != ']') p++;
        if (p < line.len) p++;
        while (p < line.len && (line.data[p] == ' ' || line.data[p] == '\t')) p++;
    }
    if (p >= line.len || line.data[p] != '{') return STR_EMPTY;
    isize t0 = ++p;
    i32 depth = 1;
    while (p < line.len && depth > 0) {
        if (line.data[p] == '\\' && p + 1 < line.len) p++;
        else if (line.data[p] == '{') depth++;
        else if (line.data[p] == '}') depth--;
        if (depth > 0) p++;
    }
    return (depth == 0 && p > t0) ? str_trim(str_slice(line, t0, p)) : STR_EMPTY;
}

static Str nlk_extract_heading_text(Str line, b32 *out_is_org) {
    if (out_is_org) *out_is_org = 0;
    if (!line.data || line.len < 2) return STR_EMPTY;
    isize p = 0;
    while (p < line.len && p < NLK_MD_MAX_INDENT && line.data[p] == ' ') p++;
    if (p < line.len && line.data[p] == '#') {
        isize hp = p;
        while (hp < line.len && line.data[hp] == '#' && hp - p < NLK_HEAD_MAX_LEVEL) hp++;
        if (hp > p && hp < line.len && (line.data[hp] == ' ' || line.data[hp] == '\t')) {
            return nlk_trim_trailing_marker(str_slice(line, hp + 1, line.len), '#');
        }
    }
    if (line.data[0] == '=' || line.data[0] == '*') {
        u8 mc = line.data[0];
        isize mp = 0;
        while (mp < line.len && line.data[mp] == mc && mp < NLK_HEAD_MAX_LEVEL) mp++;
        if (mp > 0 && mp < line.len && (line.data[mp] == ' ' || line.data[mp] == '\t')) {
            if (out_is_org) *out_is_org = (mc == '*') ? 1 : 0;
            Str raw = str_slice(line, mp + 1, line.len);
            return (mc == '=') ? nlk_trim_trailing_marker(raw, '=') : str_trim(raw);
        }
    }
    return nlk_extract_latex_heading(line);
}

static Str nlk_slugify_heading(Str text, char *out, isize cap, b32 collapse_dash) {
    StrBuf sb = sb_from_buf(out, cap);
    isize i = 0;
    while (i < text.len) {
        if (text.data[i] == '[') {
            Str lbl = STR_EMPTY;
            isize rp = IDX_NONE;
            if (nlk_parse_md_link_at(text, i, &lbl, 0, &rp)) {
                for (isize k = 0; k < lbl.len; ++k) {
                    u8 ch = lbl.data[k];
                    if (ch == ' ' || ch == '\t' || ch == '-') {
                        if (!collapse_dash || (sb.len > 0 && sb.buf[sb.len - 1] != '-')) sb_char(&sb, '-');
                    } else if (ascii_is_alnum(ch) || ch == '_' || ch >= (u8)UTF8_ASCII_LIMIT) {
                        sb_char(&sb, (char)ascii_lower(ch));
                    }
                }
                i = rp + 1;
                continue;
            }
        }
        u8 ch = text.data[i++];
        if (ch == ' ' || ch == '\t' || ch == '-') {
            if (!collapse_dash || (sb.len > 0 && sb.buf[sb.len - 1] != '-')) sb_char(&sb, '-');
        } else if (ascii_is_alnum(ch) || ch == '_' || ch >= (u8)UTF8_ASCII_LIMIT) {
            sb_char(&sb, (char)ascii_lower(ch));
        }
    }
    while (collapse_dash && sb.len > 0 && sb.buf[sb.len - 1] == '-') {
        sb.len--;
        sb.buf[sb.len] = 0;
    }
    return str_make(sb.buf, sb.len);
}

static b32 nlk_fence_toggle(Str line, b32 *io_in_fence, u8 *io_ch, i32 *io_len) {
    isize p = 0;
    while (p < line.len && p < NLK_MD_MAX_INDENT && line.data[p] == ' ') p++;
    if (p >= line.len || (line.data[p] != '`' && line.data[p] != '~')) return 0;
    u8 ch = line.data[p];
    isize s = p;
    while (p < line.len && line.data[p] == ch) p++;
    i32 n = (i32)(p - s);
    if (n < NLK_FENCE_MIN_LEN) return 0;
    if (!*io_in_fence) {
        *io_in_fence = 1;
        *io_ch = ch;
        *io_len = n;
        return 1;
    }
    if (ch == *io_ch && n >= *io_len) {
        *io_in_fence = 0;
        *io_ch = 0;
        *io_len = 0;
        return 1;
    }
    return 0;
}

static i64 nlk_find_heading_line(const NoteDoc *doc, SynLang lang, Str anchor) {
    if (!doc || !nlk_is_anchor_target(anchor)) return IDX_NONE;
    Str raw_slug = str_slice(anchor, 1, anchor.len);
    ArenaTemp scratch = scratch_begin(0, 0);
    char *want_ex_b = arena_push_raw(scratch.arena, char, NLK_SLUG_CAP);
    char *want_nm_b = arena_push_raw(scratch.arena, char, NLK_SLUG_CAP);
    char *got_ex_b = arena_push_raw(scratch.arena, char, NLK_SLUG_CAP);
    char *got_nm_b = arena_push_raw(scratch.arena, char, NLK_SLUG_CAP);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);

    Str want_ex = nlk_slugify_heading(raw_slug, want_ex_b, NLK_SLUG_CAP, 0);
    Str want_nm = nlk_slugify_heading(raw_slug, want_nm_b, NLK_SLUG_CAP, 1);
    if (want_nm.len <= 0) {
        scratch_end(scratch);
        return IDX_NONE;
    }

    i64 total = i64_min(doc_total_lines(doc), (i64)NLK_ANCHOR_SCAN_MAX);
    b32 in_fence = 0;
    u8 fch = 0;
    i32 flen = 0;
    i64 pri_ex = IDX_NONE;
    i64 pri_nm = IDX_NONE;
    i64 org_ex = IDX_NONE;
    i64 org_nm = IDX_NONE;

    for (i64 li = 0; li < total && pri_ex == IDX_NONE; ++li) {
        i64 lread = doc_read_line(doc, li, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        Str line = str_make(lbuf, (isize)lread);
        if (nlk_fence_toggle(line, &in_fence, &fch, &flen) || in_fence) continue;
        b32 is_org = 0;
        Str title = nlk_extract_heading_text(line, &is_org);
        if (title.len <= 0) continue;
        Str got_ex = nlk_slugify_heading(title, got_ex_b, NLK_SLUG_CAP, 0);
        Str got_nm = nlk_slugify_heading(title, got_nm_b, NLK_SLUG_CAP, 1);
        b32 is_fallback = (is_org && lang == SYN_LANG_MARKDOWN) ? 1 : 0;
        if (want_ex.len > 0 && str_eq(got_ex, want_ex)) {
            if (!is_fallback) pri_ex = li;
            else if (org_ex == IDX_NONE) org_ex = li;
        } else if (str_eq(got_nm, want_nm)) {
            if (!is_fallback && pri_nm == IDX_NONE) pri_nm = li;
            else if (is_fallback && org_nm == IDX_NONE) org_nm = li;
        }
    }
    scratch_end(scratch);
    if (pri_ex != IDX_NONE) return pri_ex;
    if (pri_nm != IDX_NONE) return pri_nm;
    if (org_ex != IDX_NONE) return org_ex;
    return org_nm;
}

static Str nlk_pct_decode(Arena *a, Str s) {
    if (!a || !s.data || s.len <= 0 || str_find(s, STR("%")) < 0) return s;
    u8 *dst = arena_push_raw(a, u8, s.len + 1);
    isize n = 0;
    for (isize i = 0; i < s.len; ++i) {
        i32 hi = (s.data[i] == '%' && i + NLK_PCT_STEP < s.len) ? str_hex_val(s.data[i + 1]) : IDX_NONE;
        i32 lo = (hi >= 0) ? str_hex_val(s.data[i + NLK_PCT_STEP]) : IDX_NONE;
        if (lo >= 0) {
            dst[n++] = (u8)((hi << NLK_PCT_SHIFT) | lo);
            i += NLK_PCT_STEP;
        } else dst[n++] = s.data[i];
    }
    dst[n] = 0u;
    return str_make(dst, n);
}

static b32 nlk_tsv_next_row(Str raw, isize *io_pos, Str *out_c0, Str *out_c1, Str *out_c2) {
    while (*io_pos < raw.len) {
        isize ls = *io_pos;
        while (*io_pos < raw.len && raw.data[*io_pos] != '\n') (*io_pos)++;
        isize le = (*io_pos > ls && raw.data[*io_pos - 1] == '\r') ? (*io_pos - 1) : *io_pos;
        if (*io_pos < raw.len && raw.data[*io_pos] == '\n') (*io_pos)++;
        if (le <= ls) continue;
        Cut c1 = str_cut(str_slice(raw, ls, le), '\t');
        Cut c2 = c1.ok ? str_cut(c1.tail, '\t') : (Cut){0};
        if (!c2.ok) continue;
        *out_c0 = c1.head;
        *out_c1 = c2.head;
        *out_c2 = c2.tail;
        return 1;
    }
    return 0;
}

static i64 nlk_scan_anchors_tsv(const NoteAsset *a, Str want_path, Str want_frag) {
    if (!a || !a->bytes || a->len <= 0) return IDX_NONE;
    Str raw = str_make(a->bytes, a->len), c0 = STR_EMPTY, rp = STR_EMPTY, rid = STR_EMPTY;
    i64 m_ex = IDX_NONE, m_nc = IDX_NONE, m_ce = IDX_NONE, m_cn = IDX_NONE, m_ie = IDX_NONE, m_in = IDX_NONE;
    isize pos = 0;
    while (m_ex == IDX_NONE && nlk_tsv_next_row(raw, &pos, &c0, &rp, &rid)) {
        i64 ln = IDX_NONE;
        if (!str_parse_i64(str_trim(c0), &ln) || ln < 0) continue;
        if (want_path.len > 0) {
            b32 pe = str_eq(rp, want_path), pn = pe || str_eq_nocase(rp, want_path);
            b32 ie = str_eq(rid, want_frag), inc = ie || str_eq_nocase(rid, want_frag);
            if (pe && ie) m_ex = ln;
            else if (pn && inc && m_nc == IDX_NONE) m_nc = ln;
            else if (want_frag.len > 0) {
                if (pe && rid.len == 0 && m_ce == IDX_NONE) m_ce = ln;
                else if (pn && rid.len == 0 && m_cn == IDX_NONE) m_cn = ln;
                else if (ie && m_ie == IDX_NONE) m_ie = ln;
                else if (inc && m_in == IDX_NONE) m_in = ln;
            }
        } else if (want_frag.len > 0) {
            if (str_eq(rid, want_frag)) m_ex = ln;
            else if (str_eq_nocase(rid, want_frag) && m_nc == IDX_NONE) m_nc = ln;
        }
    }
    if (m_ex != IDX_NONE) return m_ex;
    if (m_nc != IDX_NONE) return m_nc;
    if (m_ce != IDX_NONE) return m_ce;
    if (m_cn != IDX_NONE) return m_cn;
    return (m_ie != IDX_NONE) ? m_ie : m_in;
}

static i64 nlk_scan_toc_tsv_slug(const NoteAsset *a, Str raw_slug) {
    if (!a || !a->bytes || a->len <= 0 || raw_slug.len <= 0) return IDX_NONE;
    ArenaTemp sc = scratch_begin(0, 0);
    char *wex_b = arena_push_raw(sc.arena, char, NLK_SLUG_CAP), *wnm_b = arena_push_raw(sc.arena, char, NLK_SLUG_CAP);
    char *gex_b = arena_push_raw(sc.arena, char, NLK_SLUG_CAP), *gnm_b = arena_push_raw(sc.arena, char, NLK_SLUG_CAP);
    Str wex = nlk_slugify_heading(raw_slug, wex_b, NLK_SLUG_CAP, 0), wnm = nlk_slugify_heading(raw_slug, wnm_b, NLK_SLUG_CAP, 1);
    i64 m_ex = IDX_NONE, m_nm = IDX_NONE;
    Str raw = str_make(a->bytes, a->len), c0 = STR_EMPTY, c1 = STR_EMPTY, title = STR_EMPTY;
    isize pos = 0;
    while (wnm.len > 0 && m_ex == IDX_NONE && nlk_tsv_next_row(raw, &pos, &c0, &c1, &title)) {
        i64 ln = IDX_NONE;
        if (!str_parse_i64(str_trim(c1), &ln) || ln < 0) continue;
        if (wex.len > 0 && str_eq(nlk_slugify_heading(title, gex_b, NLK_SLUG_CAP, 0), wex)) m_ex = ln;
        else if (m_nm == IDX_NONE && str_eq(nlk_slugify_heading(title, gnm_b, NLK_SLUG_CAP, 1), wnm)) m_nm = ln;
    }
    scratch_end(sc);
    return (m_ex != IDX_NONE) ? m_ex : m_nm;
}

static i64 nlk_find_epub_anchor_line(const NoteTab *tab, Str target) {
    if (!tab) return IDX_NONE;
    i64 max_ln = i64_max(0, doc_total_lines(&tab->doc) - 1), ln = IDX_NONE;
    const NoteAsset *anc = tab->assets ? note_asset_store_find(tab->assets, STR("__notedesk_anchors__.tsv")) : 0;
    const NoteAsset *toc = tab->assets ? note_asset_store_find(tab->assets, STR("__notedesk_toc__.tsv")) : 0;
    if (nlk_is_epub_uri(target)) {
        ArenaTemp sc = scratch_begin(0, 0);
        Cut cf = str_cut(str_slice(target, NLK_EPUB_SCHEME_LEN, target.len), '#');
        Str path = nlk_pct_decode(sc.arena, cf.ok ? cf.head : str_slice(target, NLK_EPUB_SCHEME_LEN, target.len));
        Str frag = cf.ok ? nlk_pct_decode(sc.arena, cf.tail) : STR_EMPTY;
        if (anc) ln = nlk_scan_anchors_tsv(anc, path, frag);
        if (ln < 0 && frag.len > 0) ln = nlk_find_heading_line(&tab->doc, tab->lang, str_fmt(sc.arena, "#%.*s", (i32)frag.len, frag.cdata));
        if (ln < 0 && frag.len > 0 && toc) ln = nlk_scan_toc_tsv_slug(toc, frag);
        scratch_end(sc);
        return (ln >= 0) ? i64_clamp(0, ln, max_ln) : IDX_NONE;
    }
    ln = nlk_find_heading_line(&tab->doc, tab->lang, target);
    if (ln >= 0) return ln;
    if (nlk_is_anchor_target(target) && (anc || toc)) {
        ArenaTemp sc = scratch_begin(0, 0);
        Str frag = nlk_pct_decode(sc.arena, str_slice(target, 1, target.len));
        if (anc) ln = nlk_scan_anchors_tsv(anc, STR_EMPTY, frag);
        if (ln < 0 && toc) ln = nlk_scan_toc_tsv_slug(toc, frag);
        scratch_end(sc);
        return (ln >= 0) ? i64_clamp(0, ln, max_ln) : IDX_NONE;
    }
    return IDX_NONE;
}

static b32 nlk_format_anchor_tooltip(const NoteTab *tab, Str s, char *out, isize cap) {
    StrBuf sb = sb_from_buf(out, cap);
    nlk_sb_trunc(&sb, s, NLK_URL_TIP_MAX);
    b32 wy = (tab && (tab->md_wysiwyg || tab->view_id == VIEW_MD_HYBRID || tab->view_id == VIEW_WORD)) ? 1 : 0;
    i64 ln = tab ? nlk_find_epub_anchor_line(tab, s) : IDX_NONE;
    if (ln >= 0) sb_fmt(&sb, " \xE2\x80\x94 %s to jump to section (line %lld)", wy ? "Click" : "Ctrl+Click", ln + 1);
    else if (tab) sb_cstr(&sb, " \xE2\x80\x94 Section not found");
    else sb_fmt(&sb, " \xE2\x80\x94 %s to jump to section", wy ? "Click" : "Ctrl+Click");
    return sb.len > 0;
}

/* ---- Optional Unity GUID / fileID / Project-Root Hooks (Guarded for Standalone Tests) ---- */

static b32 nlk_unity_resolve_project_path(const NoteApp *app, const NoteTab *tab, Str base,
                                          char *out_path, isize out_cap) {
#ifdef NOTE_UNITY_META_INCLUDED
    return note_unity_link_resolve_project_path(app, tab, base, out_path, out_cap);
#else
    (void)app;
    (void)tab;
    (void)base;
    (void)out_path;
    (void)out_cap;
    return 0;
#endif
}

static b32 nlk_unity_format_tooltip(NoteApp *app, const NoteTab *tab, Str target,
                                    char *out, isize cap) {
#ifdef NOTE_UNITY_META_INCLUDED
    return note_unity_link_format_tooltip(app, tab, target, out, cap);
#else
    (void)app;
    (void)tab;
    (void)target;
    (void)out;
    (void)cap;
    return 0;
#endif
}

static b32 nlk_unity_open_target(NoteApp *app, NoteTab *tab, Str target) {
#ifdef NOTE_UNITY_META_INCLUDED
    return note_unity_link_open_target(app, tab, target);
#else
    (void)app;
    (void)tab;
    (void)target;
    return 0;
#endif
}
