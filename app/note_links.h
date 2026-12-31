#pragma once

/*
 * app/note_links.h — Ctrl+Click URL & Local File Links + Cached Hover Details Tooltip (Pure C11).
 *
 * Included by app/note_editor_view.h right before app/note_md_wysiwyg.h so both raw text mode
 * and Markdown WYSIWYG / table views share detection, resolution, metadata caching, tooltips,
 * and open dispatch. Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, verify-ui clean.
 */

enum {
    NLK_CACHE_SLOTS      = 16,   NLK_READ_MAX_BYTES   = 256 * 1024,
    NLK_BIN_SAMPLE_BYTES = 4096, NLK_BIN_CTRL_LIMIT   = 0x20,
    NLK_BIN_DEL          = 0x7F, NLK_BIN_CTRL_DIV     = 10,
    NLK_KILO_BIN         = 1024, NLK_MEGA_BIN         = 1024 * 1024,
    NLK_GIGA_BIN         = 1024 * 1024 * 1024,
    NLK_DEC_TENTHS       = 10,   NLK_DEC_HUNDRED      = 100,
    NLK_DEC_KILO         = 1000, NLK_SIZE_BUF_CAP     = 32,
    NLK_HTTP_LEN         = 7,    NLK_HTTPS_LEN        = 8,
    NLK_FILE_SCHEME_LEN  = 7,    NLK_LOCALHOST_LEN    = 9,
    NLK_DRIVE_PFX_LEN    = 3,    NLK_WIN_URI_MIN_LEN  = 4,
    NLK_URI_ESC_LEN      = 3,    NLK_HEX_SHIFT        = 4,
    NLK_HEX_DEC_BASE     = 10,   NLK_TIP_HASH_SHIFT   = 32,
    NLK_URL_TIP_MAX      = 112,  NLK_EXT_MAX_LEN      = 12,
    NLK_STEM_SHORT_MAX   = 2,    NLK_MD_MIN_LEN       = 5,
    NLK_DOTDOT_LEN       = 3,    NLK_PATH_SEGS_MAX    = 128,
    NLK_ULINE_OFF_Y      = 2,    NLK_STAT_TRY_MAX     = 3,
};

static const f64 NLK_CACHE_TTL_SEC = 1.0;

typedef struct {
    i32 byte_s;
    i32 byte_e;
    Str target;
    b32 is_url;
} NoteLinkSpan;

typedef struct {
    b32     used;
    char    path[PATH_CAP];
    f64     checked_sec;
    u64     last_use;
    b32     exists;
    b32     is_dir;
    i64     size_bytes;
    i64     mtime_sec;
    i64     line_count;
    b32     is_binary;
    SynLang lang;
    b32     supported;
} NoteLinkMetaEntry;

typedef struct {
    NoteLinkMetaEntry slots[NLK_CACHE_SLOTS];
    u64               clock;
    u64               last_res_hash;
    f64               last_res_sec;
    b32               last_res_ok;
    i64               last_res_line;
    i32               last_res_col;
    char              last_res_path[PATH_CAP];
} NoteLinkMetaCache;

static const char *const kNlkUnsupExts[] = {
    ".pdf", ".zip", ".tar", ".gz", ".bz2", ".xz", ".7z", ".rar",
    ".mp3", ".mp4", ".mkv", ".avi", ".mov", ".webm", ".wav", ".flac", ".ogg",
    ".exe", ".dll", ".so", ".dylib", ".o", ".a", ".obj", ".bin",
    ".ttf", ".otf", ".woff", ".woff2", ".ico",
    ".doc", ".docx", ".xls", ".xlsx", ".ppt", ".pptx",
};

/* ---- Low-Level String, URL & Path Classification Helpers ---- */

static inline b32 nlk_is_sep(u8 c) { return (c == '/' || c == '\\') ? 1 : 0; }
static inline b32 nlk_is_file_uri(Str s) { return (str_starts_with_nocase(s, STR("file://")) && s.len > NLK_FILE_SCHEME_LEN) ? 1 : 0; }
static inline b32 nlk_is_drive_pfx(Str s) {
    return (s.len >= NLK_DRIVE_PFX_LEN && ascii_is_alpha(s.data[0]) && s.data[1] == ':' && nlk_is_sep(s.data[2])) ? 1 : 0;
}
static inline b32 nlk_is_abs_path(Str s) { return (s.len > 0 && (nlk_is_sep(s.data[0]) || nlk_is_drive_pfx(s))) ? 1 : 0; }

static inline b32 nlk_is_http_url(Str s) {
    if (str_starts_with_nocase(s, STR("https://"))) return (s.len > NLK_HTTPS_LEN) ? 1 : 0;
    if (str_starts_with_nocase(s, STR("http://"))) return (s.len > NLK_HTTP_LEN) ? 1 : 0;
    return 0;
}

static inline b32 nlk_set_span(NoteLinkSpan *out, isize s, isize e, Str target, b32 is_url) {
    if (out) {
        out->byte_s = (i32)s;
        out->byte_e = (i32)e;
        out->target = target;
        out->is_url = is_url;
    }
    return 1;
}

static inline b32 nlk_has_other_scheme(Str s) {
    if (nlk_is_http_url(s) || nlk_is_file_uri(s)) return 0;
    isize i = 0;
    while (i < s.len && (ascii_is_alnum(s.data[i]) || s.data[i] == '+' || s.data[i] == '-' || s.data[i] == '.')) {
        if (i == 0 && !ascii_is_alpha(s.data[i])) return 0;
        i++;
    }
    return (i >= 2 && i < s.len && s.data[i] == ':') ? 1 : 0;
}

static inline isize nlk_last_sep(Str s) {
    for (isize i = s.len - 1; i >= 0; --i) {
        if (nlk_is_sep(s.data[i])) return i;
    }
    return IDX_NONE;
}

static inline i32 nlk_hex_digit(u8 c) {
    if (c >= '0' && c <= '9') return (i32)(c - '0');
    if (c >= 'a' && c <= 'f') return (i32)(c - 'a') + NLK_HEX_DEC_BASE;
    if (c >= 'A' && c <= 'F') return (i32)(c - 'A') + NLK_HEX_DEC_BASE;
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

static isize nlk_rfind_colon_leaf(Str s, isize from) {
    for (isize i = from; i >= 0; --i) {
        if (s.data[i] == ':') return i;
        if (nlk_is_sep(s.data[i])) break;
    }
    return IDX_NONE;
}

static void nlk_split_line_col(Str raw, Str *out_base, i64 *out_line, i32 *out_col) {
    Str base = raw;
    i64 line = 0;
    i32 col = 0;
    isize c1 = nlk_rfind_colon_leaf(raw, raw.len - 1);
    i64 n1 = 0;
    if (c1 > 0 && !nlk_colon_is_drive(raw, c1) && nlk_parse_pos_int(str_slice(raw, c1 + 1, raw.len), &n1)) {
        isize c0 = nlk_rfind_colon_leaf(raw, c1 - 1);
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
    if (is_binary || !path || !path[0] || note_path_is_image(path)) return 0;
    return nlk_ext_in_list(str_from_cstr(path), kNlkUnsupExts, countof(kNlkUnsupExts)) ? 0 : 1;
}

static b32 nlk_has_known_file_ext(Str path) {
    if (!path.data || path.len < NLK_DRIVE_PFX_LEN) return 0;
    if (syn_detect_lang_by_path(path, STR_EMPTY) != SYN_LANG_PLAIN) return 1;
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

/* ---- Link & File Path Detection at Byte Column ---- */

static b32 nlk_find_md_link_at_col(Str line, i32 byte_col, NoteLinkSpan *out) {
    if (!line.data || line.len < NLK_MD_MIN_LEN) return 0;
    for (isize i = 0; i < line.len; ++i) {
        if (line.data[i] != '[') continue;
        isize start = (i > 0 && line.data[i - 1] == '!') ? (i - 1) : i;
        isize rb = IDX_NONE;
        for (isize k = i + 1; k < line.len && rb == IDX_NONE; ++k) {
            if (line.data[k] == '\\' && k + 1 < line.len) k++;
            else if (line.data[k] == '[') break;
            else if (line.data[k] == ']') rb = k;
        }
        if (rb == IDX_NONE || rb + 2 >= line.len || line.data[rb + 1] != '(') continue;
        isize p = rb + 2;
        while (p < line.len && (line.data[p] == ' ' || line.data[p] == '\t')) p++;
        if (p >= line.len) continue;

        Str dest = STR_EMPTY;
        isize rp = IDX_NONE;
        if (line.data[p] == '<') {
            isize gt = IDX_NONE;
            for (isize k = p + 1; k < line.len && gt == IDX_NONE; ++k) {
                if (line.data[k] == '<') break;
                if (line.data[k] == '>') gt = k;
            }
            if (gt == IDX_NONE || gt <= p + 1) continue;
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
            if (d_end <= p) continue;
            dest = str_slice(line, p, d_end);
            for (isize k = d_end; k < line.len && rp == IDX_NONE; ++k) {
                if (line.data[k] == ')') rp = k;
            }
        }
        if (rp == IDX_NONE || dest.len <= 0) continue;
        if ((isize)byte_col >= start && (isize)byte_col <= rp) {
            if (dest.data[0] == '#' || nlk_has_other_scheme(dest)) return 0;
            return nlk_set_span(out, start, rp + 1, dest, nlk_is_http_url(dest));
        }
        i = rp;
    }
    return 0;
}

static inline b32 nlk_is_tok_stop(u8 c) {
    return (ascii_is_space(c) || c == '"' || c == '\'' || c == '`' ||
            c == '<' || c == '>' || c == '{' || c == '}' || c == '|') ? 1 : 0;
}

static b32 nlk_has_unmatched_close(Str tok, u8 open_c, u8 close_c) {
    i32 bal = 0;
    for (isize i = 0; i < tok.len; ++i) {
        if (tok.data[i] == open_c) bal++;
        else if (tok.data[i] == close_c) bal--;
    }
    return (bal < 0) ? 1 : 0;
}

static b32 nlk_stat_exists_str(Str s) {
    if (!s.data || s.len <= 0 || s.len >= PATH_CAP) return 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    b32 ok = os_fs_stat(str_to_cstr(scratch.arena, s), 0, 0, 0);
    scratch_end(scratch);
    return ok;
}

static b32 nlk_classify_bare_token(Str line, isize tok_s, isize tok_e, NoteLinkSpan *out) {
    Str tok = str_slice(line, tok_s, tok_e);
    if (tok.len <= 0) return 0;
    if (nlk_is_http_url(tok)) return nlk_set_span(out, tok_s, tok_e, tok, 1);
    if (nlk_is_file_uri(tok)) return nlk_set_span(out, tok_s, tok_e, tok, 0);
    if (nlk_has_other_scheme(tok)) return 0;

    Str base = STR_EMPTY;
    i64 ln = 0;
    nlk_split_line_col(tok, &base, &ln, 0);
    if (base.len < 2 || !nlk_path_chars_valid(base)) return 0;
    if (str_starts_with(base, STR("//")) || str_starts_with(base, STR("/*")) ||
        str_ends_with(base, STR("*/"))) {
        return 0;
    }
    b32 in_angles = (tok_s > 0 && line.data[tok_s - 1] == '<' &&
                     tok_e < line.len && line.data[tok_e] == '>') ? 1 : 0;

    b32 accepted = 0;
    if (base.data[0] == '/' && base.data[1] != '/') {
        if (in_angles && nlk_last_sep(str_slice(base, 1, base.len)) == IDX_NONE &&
            !nlk_stat_exists_str(base)) {
            return 0;
        }
        accepted = 1;
    } else if (str_starts_with(base, STR("~/")) || str_starts_with(base, STR("~\\")) ||
               ((str_starts_with(base, STR("./")) || str_starts_with(base, STR(".\\"))) &&
                base.len >= NLK_DRIVE_PFX_LEN) ||
               ((str_starts_with(base, STR("../")) || str_starts_with(base, STR("..\\"))) &&
                base.len > NLK_DOTDOT_LEN) ||
               nlk_is_drive_pfx(base)) {
        accepted = 1;
    } else {
        isize sep = nlk_last_sep(base);
        if (sep != IDX_NONE) {
            if (str_find(base, STR("//")) >= 0) return 0;
            if (sep == base.len - 1) {
                Str dir_name = str_slice(base, 0, sep);
                accepted = (!in_angles && dir_name.len >= 2 && nlk_path_chars_valid(dir_name)) ? 1 : 0;
            } else {
                Str leaf = str_slice(base, sep + 1, base.len);
                accepted = (nlk_has_known_file_ext(base) || nlk_has_plausible_ext(leaf) ||
                            ln > 0 || nlk_stat_exists_str(base)) ? 1 : 0;
            }
        } else if (nlk_has_known_file_ext(base)) {
            isize dot = IDX_NONE;
            for (isize i = base.len - 1; i > 0 && dot == IDX_NONE; --i) {
                if (base.data[i] == '.') dot = i;
            }
            accepted = (dot > 0) ? 1 : 0;
        }
    }
    return accepted ? nlk_set_span(out, tok_s, tok_e, tok, 0) : 0;
}

static b32 note_links_find_at_col(Str line, i32 byte_col, NoteLinkSpan *out) {
    if (out) mem_zero(out, sizeof(*out));
    if (!line.data || line.len <= 0 || byte_col < 0 || (isize)byte_col >= line.len) return 0;
    if (nlk_find_md_link_at_col(line, byte_col, out)) return 1;
    if (nlk_is_tok_stop(line.data[byte_col])) return 0;

    isize s = (isize)byte_col;
    isize e = (isize)byte_col + 1;
    while (s > 0 && !nlk_is_tok_stop(line.data[s - 1])) s--;
    while (e < line.len && !nlk_is_tok_stop(line.data[e])) e++;

    while (s < e && (line.data[s] == '(' || line.data[s] == '[')) s++;
    while (e > s) {
        u8 ce = line.data[e - 1];
        b32 strip = (ce == '.' || ce == ',' || ce == ';' || ce == '!' || ce == '?' || ce == ':') ||
                    (ce == ')' && nlk_has_unmatched_close(str_slice(line, s, e), '(', ')')) ||
                    (ce == ']' && nlk_has_unmatched_close(str_slice(line, s, e), '[', ']'));
        if (!strip) break;
        e--;
    }
    if ((isize)byte_col < s || (isize)byte_col >= e) return 0;
    return nlk_classify_bare_token(line, s, e, out);
}

/* ---- Path Resolution & Normalization (Win64 Stack-Safe via Scratch Arena) ---- */

static void nlk_normalize_path(char *buf, isize cap) {
    if (!buf || cap <= 1 || !buf[0]) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    Str src = str_from_cstr(buf);
    b32 is_unix_abs = (src.len > 0 && src.data[0] == '/') ? 1 : 0;
    b32 has_drive = nlk_is_drive_pfx(src);
    b32 trail_sep = (src.len > 1 && nlk_is_sep(src.data[src.len - 1])) ? 1 : 0;
    char sep_ch = (has_drive && src.data[2] == '\\') ? '\\' : '/';
    isize pos = has_drive ? NLK_DRIVE_PFX_LEN : (is_unix_abs ? 1 : 0);

    Str *segs = arena_push_raw(scratch.arena, Str, NLK_PATH_SEGS_MAX);
    i32 nseg = 0;
    while (pos < src.len) {
        while (pos < src.len && nlk_is_sep(src.data[pos])) pos++;
        if (pos >= src.len) break;
        isize st = pos;
        while (pos < src.len && !nlk_is_sep(src.data[pos])) pos++;
        Str seg = str_slice(src, st, pos);
        if (str_eq(seg, STR("."))) continue;
        if (str_eq(seg, STR(".."))) {
            if (nseg > 0 && !str_eq(segs[nseg - 1], STR(".."))) nseg--;
            else if (!is_unix_abs && !has_drive && nseg < NLK_PATH_SEGS_MAX) segs[nseg++] = seg;
            continue;
        }
        if (nseg < NLK_PATH_SEGS_MAX) segs[nseg++] = seg;
    }

    char *out_tmp = arena_push_raw(scratch.arena, char, PATH_CAP);
    StrBuf sb = sb_from_buf(out_tmp, PATH_CAP);
    if (has_drive) sb_fmt(&sb, "%c:%c", (char)src.data[0], sep_ch);
    else if (is_unix_abs) sb_char(&sb, '/');
    for (i32 i = 0; i < nseg; ++i) {
        if (i > 0) sb_char(&sb, sep_ch);
        sb_str(&sb, segs[i]);
    }
    if (trail_sep && nseg > 0) sb_char(&sb, sep_ch);
    if (sb.len == 0) sb_char(&sb, '.');
    cstr_copy(buf, cap, str_make(sb.buf, sb.len));
    scratch_end(scratch);
}

static void nlk_join_path(Str base_dir, Str rel, char *out, isize cap) {
    StrBuf ob = sb_from_buf(out, cap);
    if (base_dir.len > 0) {
        sb_str(&ob, base_dir);
        if (!nlk_is_sep(base_dir.data[base_dir.len - 1])) sb_char(&ob, '/');
    }
    sb_str(&ob, rel);
    nlk_normalize_path(out, cap);
}

static b32 note_links_resolve_path(const NoteApp *app, const NoteTab *tab, Str raw_target,
                                   char *out_path, isize out_cap, i64 *out_line, i32 *out_col) {
    if (out_path && out_cap > 0) out_path[0] = 0;
    if (out_line) *out_line = 0;
    if (out_col) *out_col = 0;
    if (!out_path || out_cap <= 1) return 0;

    Str s = str_trim(raw_target);
    if (s.len >= 2 && s.data[0] == '<' && s.data[s.len - 1] == '>') s = str_trim(str_slice(s, 1, s.len - 1));
    if (s.len <= 0 || nlk_is_http_url(s) || nlk_has_other_scheme(s)) return 0;

    if (nlk_is_file_uri(s)) {
        s = str_slice(s, NLK_FILE_SCHEME_LEN, s.len);
        if (str_starts_with_nocase(s, STR("localhost/"))) s = str_slice(s, NLK_LOCALHOST_LEN, s.len);
        if (s.len >= NLK_WIN_URI_MIN_LEN && s.data[0] == '/' &&
            ascii_is_alpha(s.data[1]) && s.data[2] == ':' && nlk_is_sep(s.data[NLK_DRIVE_PFX_LEN])) {
            s = str_slice(s, 1, s.len);
        }
    }
    if (s.len <= 0) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *dec_buf = arena_push_raw(scratch.arena, char, PATH_CAP);
    StrBuf db = sb_from_buf(dec_buf, PATH_CAP);
    for (isize i = 0; i < s.len; ++i) {
        if (s.data[i] == '%' && i + NLK_URI_ESC_LEN <= s.len) {
            i32 hi = nlk_hex_digit(s.data[i + 1]);
            i32 lo = nlk_hex_digit(s.data[i + 2]);
            if (hi >= 0 && lo >= 0) {
                u8 ch = (u8)((hi << NLK_HEX_SHIFT) | lo);
                if (ch != 0) {
                    sb_char(&db, (char)ch);
                    i += 2;
                    continue;
                }
            }
        }
        sb_char(&db, (char)s.data[i]);
    }

    Str base = STR_EMPTY;
    i64 ln = 0;
    i32 col = 0;
    nlk_split_line_col(str_make(db.buf, db.len), &base, &ln, &col);
    if (base.len <= 0) {
        scratch_end(scratch);
        return 0;
    }
    if (out_line) *out_line = ln;
    if (out_col) *out_col = col;

    if (base.data[0] == '~' && (base.len == 1 || nlk_is_sep(base.data[1]))) {
        char *home = arena_push_raw(scratch.arena, char, PATH_CAP);
        b32 ok_home = (os_get_home_dir(home, PATH_CAP) && home[0]) ? 1 : 0;
        if (ok_home) {
            Str tail = (base.len > 1) ? str_slice(base, 2, base.len) : STR_EMPTY;
            nlk_join_path(str_from_cstr(home), tail, out_path, out_cap);
        }
        scratch_end(scratch);
        return ok_home && out_path[0] != 0;
    }

    if (nlk_is_abs_path(base)) {
        cstr_copy(out_path, out_cap, base);
        nlk_normalize_path(out_path, out_cap);
        scratch_end(scratch);
        return out_path[0] != 0;
    }

    Str tab_dir = STR_EMPTY;
    if (tab && !tab->is_scratch && tab->path[0]) {
        Str tp = str_from_cstr(tab->path);
        isize sep = nlk_last_sep(tp);
        if (sep > 0) tab_dir = str_slice(tp, 0, sep);
        else if (sep == 0) tab_dir = str_slice(tp, 0, 1);
    }
    Str open_dir = (app && app->last_open_dir[0]) ? str_from_cstr(app->last_open_dir) : STR_EMPTY;

    char *cands[NLK_STAT_TRY_MAX];
    i32 ncand = 0;
    if (tab_dir.len > 0) {
        cands[ncand] = arena_push_raw(scratch.arena, char, PATH_CAP);
        nlk_join_path(tab_dir, base, cands[ncand++], PATH_CAP);
    }
    if (open_dir.len > 0 && !str_eq(open_dir, tab_dir)) {
        cands[ncand] = arena_push_raw(scratch.arena, char, PATH_CAP);
        nlk_join_path(open_dir, base, cands[ncand++], PATH_CAP);
    }
    cands[ncand] = arena_push_raw(scratch.arena, char, PATH_CAP);
    cstr_copy(cands[ncand], PATH_CAP, base);
    nlk_normalize_path(cands[ncand++], PATH_CAP);

    const char *chosen = cands[0];
    for (i32 i = 0; i < ncand; ++i) {
        if (os_fs_stat(cands[i], 0, 0, 0)) {
            chosen = cands[i];
            break;
        }
    }
    cstr_copy_cstr(out_path, out_cap, chosen);
    scratch_end(scratch);
    return out_path[0] != 0;
}

/* ---- Bounded 16-Slot LRU File Metadata Cache ---- */

static b32 nlk_buf_is_binary(const u8 *data, isize len) {
    if (!data || len <= 0) return 0;
    isize sample = isize_min(len, (isize)NLK_BIN_SAMPLE_BYTES);
    isize ctrl = 0;
    for (isize i = 0; i < sample; ++i) {
        u8 b = data[i];
        if (b == 0) return 1;
        if ((b < (u8)NLK_BIN_CTRL_LIMIT && b != '\t' && b != '\n' && b != '\r' && b != '\f' && b != '\v') ||
            b == (u8)NLK_BIN_DEL) ctrl++;
    }
    return ((ctrl * (isize)NLK_BIN_CTRL_DIV) > sample) ? 1 : 0;
}

static i64 nlk_count_lines(const u8 *data, isize len) {
    if (!data || len <= 0) return 0;
    i64 lines = (data[len - 1] != '\n') ? 1 : 0;
    for (isize i = 0; i < len; ++i) {
        if (data[i] == '\n') lines++;
    }
    return lines;
}

static NoteLinkMetaCache *nlk_cache_ensure(NoteApp *app) {
    if (!app) return 0;
    if (!app->link_meta_cache) app->link_meta_cache = os_mem_calloc(1, sizeof(NoteLinkMetaCache));
    return (NoteLinkMetaCache *)app->link_meta_cache;
}

static b32 nlk_resolve_cached(NoteApp *app, const NoteTab *tab, Str raw, f64 now_sec,
                              char *out_path, isize out_cap, i64 *out_line, i32 *out_col) {
    NoteLinkMetaCache *cache = nlk_cache_ensure(app);
    u64 h = hash64_str(raw);
    if (tab && !tab->is_scratch && tab->path[0]) h ^= hash64_str(str_from_cstr(tab->path));
    if (app && app->last_open_dir[0]) h ^= hash64_str(str_from_cstr(app->last_open_dir));
    if (cache && cache->last_res_hash == h && now_sec > 0.0 && cache->last_res_sec > 0.0 &&
        (now_sec - cache->last_res_sec) >= 0.0 && (now_sec - cache->last_res_sec) <= NLK_CACHE_TTL_SEC) {
        if (out_line) *out_line = cache->last_res_line;
        if (out_col) *out_col = cache->last_res_col;
        if (cache->last_res_ok) cstr_copy_cstr(out_path, out_cap, cache->last_res_path);
        else if (out_path && out_cap > 0) out_path[0] = 0;
        return cache->last_res_ok;
    }
    i64 ln = 0;
    i32 col = 0;
    b32 ok = note_links_resolve_path(app, tab, raw, out_path, out_cap, &ln, &col);
    if (out_line) *out_line = ln;
    if (out_col) *out_col = col;
    if (cache) {
        cache->last_res_hash = h;
        cache->last_res_sec = now_sec;
        cache->last_res_ok = ok;
        cache->last_res_line = ln;
        cache->last_res_col = col;
        cstr_copy_cstr(cache->last_res_path, PATH_CAP, ok ? out_path : "");
    }
    return ok;
}

static const NoteLinkMetaEntry *nlk_meta_get(NoteApp *app, const char *resolved, f64 now_sec) {
    if (!app || !resolved || !resolved[0]) return 0;
    NoteLinkMetaCache *cache = nlk_cache_ensure(app);
    if (!cache) return 0;
    NoteLinkMetaEntry *slot = 0;
    NoteLinkMetaEntry *empty = 0;
    NoteLinkMetaEntry *oldest = 0;
    for (i32 i = 0; i < NLK_CACHE_SLOTS; ++i) {
        NoteLinkMetaEntry *e = &cache->slots[i];
        if (!e->used) {
            if (!empty) empty = e;
            continue;
        }
        if (cstr_eq(e->path, resolved)) {
            slot = e;
            break;
        }
        if (!oldest || e->last_use < oldest->last_use) oldest = e;
    }
    if (slot && now_sec > 0.0 && slot->checked_sec > 0.0 &&
        (now_sec - slot->checked_sec) >= 0.0 && (now_sec - slot->checked_sec) <= NLK_CACHE_TTL_SEC) {
        slot->last_use = ++cache->clock;
        return slot;
    }

    i64 sz = 0;
    i64 mt = 0;
    b32 is_dir = 0;
    b32 exists = os_fs_stat(resolved, &sz, &mt, &is_dir);
    if (slot && slot->exists == exists && slot->is_dir == is_dir &&
        slot->size_bytes == sz && slot->mtime_sec == mt) {
        slot->checked_sec = now_sec;
        slot->last_use = ++cache->clock;
        return slot;
    }

    if (!slot) slot = empty ? empty : oldest;
    mem_zero(slot, sizeof(*slot));
    slot->used = 1;
    cstr_copy_cstr(slot->path, PATH_CAP, resolved);
    slot->checked_sec = now_sec;
    slot->last_use = ++cache->clock;
    slot->exists = exists;
    slot->is_dir = is_dir;
    slot->size_bytes = sz;
    slot->mtime_sec = mt;
    slot->line_count = IDX_NONE;
    slot->lang = SYN_LANG_PLAIN;

    if (exists && !is_dir) {
        b32 ext_ok = note_links_is_supported_file(resolved, 0);
        slot->supported = ext_ok;
        if (ext_ok) {
            Str rstr = str_from_cstr(resolved);
            slot->lang = syn_detect_lang_by_path(rstr, STR_EMPTY);
            if (sz == 0) slot->line_count = 0;
            else if (sz > 0 && sz <= (i64)NLK_READ_MAX_BYTES) {
                u8 *raw = 0;
                isize raw_len = 0;
                if (os_fs_read_file(resolved, NLK_READ_MAX_BYTES, &raw, &raw_len) && raw) {
                    slot->is_binary = nlk_buf_is_binary(raw, raw_len);
                    slot->supported = note_links_is_supported_file(resolved, slot->is_binary);
                    if (!slot->is_binary) {
                        slot->line_count = nlk_count_lines(raw, raw_len);
                        if (slot->lang == SYN_LANG_PLAIN && raw_len > 0) {
                            slot->lang = syn_detect_lang_by_path(rstr, str_make(raw, isize_min(raw_len, (isize)SYN_MAX_DETECT_BYTES)));
                        }
                    }
                }
                if (raw) os_mem_free(raw);
            }
        }
    }
    return slot;
}

/* ---- Tooltip Formatting & Hover Presentation ---- */

static void nlk_fmt_scaled_bytes(i64 bytes, i64 unit, i64 dec_lim, const char *sfx, char *dst, isize cap) {
    i64 tenths = (bytes * (i64)NLK_DEC_TENTHS + unit / 2) / unit;
    i64 whole = tenths / (i64)NLK_DEC_TENTHS;
    i64 frac = tenths % (i64)NLK_DEC_TENTHS;
    if (whole < dec_lim) cstr_fmt(dst, cap, "%lld.%lld%s", whole, frac, sfx);
    else cstr_fmt(dst, cap, "%lld%s", whole, sfx);
}

static void nlk_fmt_bytes(i64 bytes, char *dst, isize cap) {
    if (!dst || cap <= 1) return;
    if (bytes < 0) bytes = 0;
    if (bytes < (i64)NLK_KILO_BIN) cstr_fmt(dst, cap, "%lld B", bytes);
    else if (bytes < (i64)NLK_MEGA_BIN) nlk_fmt_scaled_bytes(bytes, (i64)NLK_KILO_BIN, (i64)NLK_DEC_HUNDRED, " KB", dst, cap);
    else if (bytes < (i64)NLK_GIGA_BIN) nlk_fmt_scaled_bytes(bytes, (i64)NLK_MEGA_BIN, (i64)NLK_DEC_HUNDRED, " MB", dst, cap);
    else nlk_fmt_scaled_bytes(bytes, (i64)NLK_GIGA_BIN, (i64)NLK_DEC_KILO, " GB", dst, cap);
}

static Str nlk_basename(Str path) {
    while (path.len > 1 && nlk_is_sep(path.data[path.len - 1])) path.len--;
    isize sep = nlk_last_sep(path);
    return (sep != IDX_NONE && sep + 1 < path.len) ? str_slice(path, sep + 1, path.len) : path;
}

static b32 note_links_format_tooltip(NoteApp *app, const NoteTab *tab, Str raw_target, char *out, isize cap) {
    if (!out || cap <= 1) return 0;
    out[0] = 0;
    Str s = str_trim(raw_target);
    if (s.len <= 0) return 0;

    if (nlk_is_http_url(s)) {
        StrBuf sb = sb_from_buf(out, cap);
        if (s.len > NLK_URL_TIP_MAX) {
            isize cut = NLK_URL_TIP_MAX;
            while (cut > 0 && (s.data[cut] & UTF8_CONT_MASK) == UTF8_CONT_TAG) cut--;
            sb_fmt(&sb, "%.*s...", (i32)cut, s.cdata);
        } else {
            sb_str(&sb, s);
        }
        sb_cstr(&sb, " \xC2\xB7 Ctrl+Click to open in browser");
        return sb.len > 0;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    char *resolved = arena_push_raw(scratch.arena, char, PATH_CAP);
    i64 line = 0;
    i32 col = 0;
    f64 now_sec = app ? app->last_time_sec : 0.0;
    if (!nlk_resolve_cached(app, tab, s, now_sec, resolved, PATH_CAP, &line, &col)) {
        scratch_end(scratch);
        return 0;
    }

    const NoteLinkMetaEntry *meta = nlk_meta_get(app, resolved, now_sec);
    if (!meta) {
        NoteLinkMetaEntry *lm = arena_push(scratch.arena, NoteLinkMetaEntry, 1);
        lm->line_count = IDX_NONE;
        lm->exists = os_fs_stat(resolved, &lm->size_bytes, &lm->mtime_sec, &lm->is_dir);
        lm->supported = note_links_is_supported_file(resolved, 0);
        lm->lang = syn_detect_lang_by_path(str_from_cstr(resolved), STR_EMPTY);
        meta = lm;
    }

    Str name = nlk_basename(str_from_cstr(resolved));
    StrBuf sb = sb_from_buf(out, cap);
    if (!meta->exists) {
        sb_fmt(&sb, "%.*s \xE2\x80\x94 File not found", (i32)name.len, name.cdata ? name.cdata : "");
    } else if (meta->is_dir) {
        b32 has_sl = (name.len > 0 && nlk_is_sep(name.data[name.len - 1])) ? 1 : 0;
        sb_fmt(&sb, "%.*s%s \xE2\x80\x94 Directory \xC2\xB7 Ctrl+Click to open folder",
               (i32)name.len, name.cdata ? name.cdata : "", has_sl ? "" : "/");
    } else {
        char sz_buf[NLK_SIZE_BUF_CAP];
        nlk_fmt_bytes(meta->size_bytes, sz_buf, NLK_SIZE_BUF_CAP);
        if (meta->supported) {
            Str lang_lbl = syn_lang_label(meta->lang);
            sb_fmt(&sb, "%.*s \xE2\x80\x94 %.*s \xC2\xB7 %s",
                   (i32)name.len, name.cdata ? name.cdata : "",
                   (i32)lang_lbl.len, lang_lbl.cdata ? lang_lbl.cdata : "Text", sz_buf);
            if (meta->line_count >= 0) {
                sb_fmt(&sb, " \xC2\xB7 %lld %s", meta->line_count, (meta->line_count == 1) ? "line" : "lines");
            }
            sb_cstr(&sb, " \xC2\xB7 Ctrl+Click to open");
            if (line > 0) {
                if (col > 0) sb_fmt(&sb, " (line %lld:%d)", line, col);
                else sb_fmt(&sb, " (line %lld)", line);
            }
        } else {
            const char *kind = note_path_is_image(resolved) ? "Image" : "External file";
            sb_fmt(&sb, "%.*s \xE2\x80\x94 %s \xC2\xB7 %s \xC2\xB7 Ctrl+Click to open externally",
                   (i32)name.len, name.cdata ? name.cdata : "", kind, sz_buf);
        }
    }
    scratch_end(scratch);
    return sb.len > 0;
}

static void note_links_set_hover_tip(NoteUi *ui, Rect anchor, Str tip, b32 below) {
    if (!ui || !ui->app || !ui->f.inp || tip.len <= 0) return;
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    if (inp->btn_down[OS_MBTN_LEFT] || inp->btn_down[OS_MBTN_RIGHT] || inp->btn_down[OS_MBTN_MIDDLE]) return;
    u64 h = hash64_bytes(tip.data, tip.len) ^
            ((u64)(u32)anchor.x << NLK_TIP_HASH_SHIFT) ^ (u64)(u32)anchor.y;
    if (h != app->hover_tooltip.hover_hash) {
        app->hover_tooltip.hover_hash = h;
        app->hover_tooltip.hover_since_sec = ui->now_sec;
    }
    app->hover_tooltip.active = 1;
    app->hover_tooltip.anchor_x = anchor.x + anchor.w / 2;
    app->hover_tooltip.anchor_y = below ? (anchor.y + anchor.h) : anchor.y;
    app->hover_tooltip.place_below = below;
    cstr_copy(app->hover_tooltip.text, (isize)sizeof(app->hover_tooltip.text), tip);
    app->anchors.hit_tooltip = 1;
}

/* ---- Link Open Dispatch (URL / Folder / In-App Tab + Line Jump / External App) ---- */

static b32 note_links_open_target(NoteApp *app, NoteTab *tab, Str raw_target) {
    if (!app || raw_target.len <= 0) return 0;
    Str s = str_trim(raw_target);
    if (s.len <= 0) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    if (nlk_is_http_url(s)) {
        char *url_buf = arena_push_raw(scratch.arena, char, URL_CAP);
        b32 valid = (s.len < URL_CAP) ? 1 : 0;
        if (valid) {
            cstr_copy(url_buf, URL_CAP, s);
            valid = str_url_is_http(url_buf);
        }
        if (!valid) {
            note_app_set_status(app, "Blocked invalid link URL");
            scratch_end(scratch);
            return 0;
        }
        os_open_url(url_buf);
        note_app_set_status(app, "Opened URL in browser");
        scratch_end(scratch);
        return 1;
    }

    char *resolved = arena_push_raw(scratch.arena, char, PATH_CAP);
    i64 line = 0;
    i32 col = 0;
    if (!note_links_resolve_path(app, tab, s, resolved, PATH_CAP, &line, &col)) {
        scratch_end(scratch);
        return 0;
    }

    Str name = nlk_basename(str_from_cstr(resolved));
    i64 sz = 0;
    i64 mt = 0;
    b32 is_dir = 0;
    if (!os_fs_stat(resolved, &sz, &mt, &is_dir)) {
        note_app_set_status_fmt(app, "File not found: %.*s", (i32)name.len, name.cdata ? name.cdata : "");
        scratch_end(scratch);
        return 0;
    }
    if (is_dir) {
        os_open_folder(resolved);
        note_app_set_status_fmt(app, "Opened folder: %.*s", (i32)name.len, name.cdata ? name.cdata : "");
        scratch_end(scratch);
        return 1;
    }

    const NoteLinkMetaEntry *meta = nlk_meta_get(app, resolved, app->last_time_sec);
    b32 supported = meta ? meta->supported : note_links_is_supported_file(resolved, 0);
    if (supported) {
        i32 ti = note_app_open_path_ex(app, resolved, 0, 0);
        if (ti < 0) {
            scratch_end(scratch);
            return 0;
        }
        if (line > 0 && ti < app->tab_count) {
            NoteTab *dst = &app->tabs[ti];
            i64 tot = doc_total_lines(&dst->doc);
            i64 line_no = i64_clamp(1, line, i64_max(1, tot));
            i64 ls = 0;
            i64 le = 0;
            doc_line_bounds(&dst->doc, line_no - 1, &ls, &le, 0);
            i64 off = ls;
            for (i32 c_i = 1; c_i < col && off < le; ++c_i) off = doc_step_right(&dst->doc, off);
            doc_move_cursor(&dst->doc, off, 0);
            dst->preferred_x_px = IDX_NONE;
            note_app_center_cursor(app, dst);
        }
        scratch_end(scratch);
        return 1;
    }

    os_open_path(resolved);
    note_app_set_status_fmt(app, "Opened externally: %.*s", (i32)name.len, name.cdata ? name.cdata : "");
    scratch_end(scratch);
    return 1;
}

/* ---- Editor Hover Tooltip, Ctrl-Underline & Ctrl+Click Handler ---- */

static b32 nlk_needs_disk_confirm(Str line, const NoteLinkSpan *sp) {
    if (sp->is_url || nlk_is_file_uri(sp->target)) return 0;
    if (sp->byte_s < sp->byte_e && line.data[sp->byte_s] == '[') return 0;
    if (sp->byte_s + 1 < sp->byte_e && line.data[sp->byte_s] == '!' && line.data[sp->byte_s + 1] == '[') return 0;
    Str base = STR_EMPTY;
    nlk_split_line_col(sp->target, &base, 0, 0);
    if (nlk_is_abs_path(base) || str_starts_with(base, STR("~/")) ||
        str_starts_with(base, STR("./")) || str_starts_with(base, STR("../"))) return 0;
    if (base.len > 1 && nlk_is_sep(base.data[base.len - 1])) return 1;
    if (nlk_last_sep(base) != IDX_NONE) return 0;
    return ((str_ends_with_nocase(base, STR(".h")) || str_ends_with_nocase(base, STR(".c"))) &&
            (base.len - 2) <= NLK_STEM_SHORT_MAX) ? 1 : 0;
}

static b32 note_links_editor_hover_and_click(NoteUi *ui, NoteTab *tab,
                                             const VisRowInfo *rows, const Str *row_lines, i32 row_count,
                                             const EditorHitCtx *hit_ctx, b32 hot, b32 md_wy,
                                             NoteLinkSpan *out_hl_span, i64 *out_hl_line) {
    if (out_hl_span) mem_zero(out_hl_span, sizeof(*out_hl_span));
    if (out_hl_line) *out_hl_line = IDX_NONE;
    if (!ui || !ui->app || !ui->f.inp || !tab || !rows || !row_lines || !hit_ctx || !hot || row_count <= 0) return 0;
    if (tab->selecting_text || tab->drag_text_state != DRAG_TEXT_IDLE || tab->drag_img_pending) return 0;
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    if (!ui_region_contains(hit_ctx->text_r, inp->mouse_x, inp->mouse_y)) return 0;

    i32 hit_r = IDX_NONE;
    for (i32 ri = 0; ri < row_count; ++ri) {
        if (inp->mouse_y >= rows[ri].y && inp->mouse_y < rows[ri].y + rows[ri].row_h) {
            hit_r = ri;
            break;
        }
    }
    if (hit_r == IDX_NONE) return 0;
    const VisRowInfo *vr = &rows[hit_r];
    if (md_wy && vr->md_kind != 0) return 0;

    Str lstr = row_lines[hit_r];
    if (!lstr.data || vr->seg_end <= vr->seg_start) return 0;
    i32 rel_x = inp->mouse_x - hit_ctx->base_x;
    if (rel_x < 0) return 0;
    i32 seg_w = note_measure_span_px(lstr, vr->seg_start, vr->seg_end, 0,
                                     OS_FONT_MONO, hit_ctx->fpx, hit_ctx->eff_tab_w);
    if (rel_x >= seg_w) return 0;

    i32 bcol = (i32)note_byte_from_x_px(lstr, vr->seg_start, vr->seg_end, rel_x,
                                        OS_FONT_MONO, hit_ctx->fpx, hit_ctx->eff_tab_w);
    NoteLinkSpan sp;
    b32 found = (bcol < vr->seg_end) && note_links_find_at_col(lstr, bcol, &sp);
    if (!found && bcol > vr->seg_start) found = note_links_find_at_col(lstr, bcol - 1, &sp);
    if (!found) return 0;

    i32 vis_s = i32_clamp(vr->seg_start, sp.byte_s, vr->seg_end);
    i32 vis_e = i32_clamp(vis_s, sp.byte_e, vr->seg_end);
    if (vis_e <= vis_s) return 0;
    i32 sx0 = hit_ctx->base_x + note_measure_span_px(lstr, vr->seg_start, vis_s, 0, OS_FONT_MONO, hit_ctx->fpx, hit_ctx->eff_tab_w);
    i32 sx1 = hit_ctx->base_x + note_measure_span_px(lstr, vr->seg_start, vis_e, 0, OS_FONT_MONO, hit_ctx->fpx, hit_ctx->eff_tab_w);
    Rect span_r = rect_make(sx0, vr->y, i32_max(1, sx1 - sx0), vr->row_h);
    if (!ui_region_contains(span_r, inp->mouse_x, inp->mouse_y)) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    if (nlk_needs_disk_confirm(lstr, &sp)) {
        char *chk_path = arena_push_raw(scratch.arena, char, PATH_CAP);
        b32 ok_res = nlk_resolve_cached(app, tab, sp.target, ui->now_sec, chk_path, PATH_CAP, 0, 0);
        const NoteLinkMetaEntry *m = ok_res ? nlk_meta_get(app, chk_path, ui->now_sec) : 0;
        if (!m || !m->exists) {
            scratch_end(scratch);
            return 0;
        }
    }

    char *tip_buf = arena_push_raw(scratch.arena, char, NOTE_TIP_CAP);
    if (note_links_format_tooltip(app, tab, sp.target, tip_buf, NOTE_TIP_CAP)) {
        note_links_set_hover_tip(ui, span_r, str_from_cstr(tip_buf), 0);
    }
    scratch_end(scratch);

    if ((inp->mods & OS_MOD_CTRL) != 0u) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
        if (out_hl_span) *out_hl_span = sp;
        if (out_hl_line) *out_hl_line = vr->line_idx;
        if (inp->btn_pressed[OS_MBTN_LEFT]) {
            note_app_close_popover(app, 1);
            app->focus = FOCUS_EDITOR;
            (void)note_links_open_target(app, tab, sp.target);
            *ui->f.needs_redraw = 1;
            return 1;
        }
    }
    return 0;
}

static void note_links_draw_row_underline(SwCanvas *c, const ThemePalette *th,
                                          const VisRowInfo *vr, Str lstr,
                                          const NoteLinkSpan *hl_span, i64 hl_line,
                                          i32 base_x, i32 row_y, i32 lh, i32 fpx, i32 eff_tab_w) {
    if (!c || !th || !vr || !hl_span || hl_line != vr->line_idx) return;
    i32 vis_s = i32_clamp(vr->seg_start, hl_span->byte_s, vr->seg_end);
    i32 vis_e = i32_clamp(vis_s, hl_span->byte_e, vr->seg_end);
    if (vis_e <= vis_s) return;
    i32 sx0 = base_x + note_measure_span_px(lstr, vr->seg_start, vis_s, 0, OS_FONT_MONO, fpx, eff_tab_w);
    i32 sx1 = base_x + note_measure_span_px(lstr, vr->seg_start, vis_e, 0, OS_FONT_MONO, fpx, eff_tab_w);
    if (sx1 <= sx0) return;
    draw_rect_fill(c, rect_make(sx0, row_y + i32_max(1, lh - NLK_ULINE_OFF_Y), sx1 - sx0, 1), th->accent_bg);
}

#if defined(NOTE_LINKS_IMPL) || defined(NOTE_MD_IMG_IMPL)
void note_link_meta_cache_free(NoteApp *app) {
    if (!app || !app->link_meta_cache) return;
    os_mem_free(app->link_meta_cache);
    app->link_meta_cache = 0;
}
#endif
