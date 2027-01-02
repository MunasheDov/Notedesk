#pragma once

/*
 * app/note_format_c.h — Built-in C / C-Family Brace-Language Formatter (Pure C11).
 * Included by app/note_format.h. Zero libc, zero OS headers.
 */

enum {
    FMTC_SWITCH_BITS = 63,
    FMTC_CASE_KW_LEN = 4,
    FMTC_DEF_KW_LEN  = 7,
    FMTC_SW_KW_LEN   = 6,
    FMTC_PUB_KW_LEN  = 6,
    FMTC_PRI_KW_LEN  = 7,
    FMTC_PRO_KW_LEN  = 9,
    FMTC_RAW_DELIM_CAP = 16,
};

static b32 fmt_lang_is_clike(SynLang lang) {
    return (lang == SYN_LANG_C || lang == SYN_LANG_CPP || lang == SYN_LANG_RUST ||
            lang == SYN_LANG_JS || lang == SYN_LANG_GO || lang == SYN_LANG_JAVA ||
            lang == SYN_LANG_CSHARP || lang == SYN_LANG_ZIG || lang == SYN_LANG_ODIN) ? 1 : 0;
}

static b32 fmtc_is_ident_ch(u8 c) {
    return (c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9')) ? 1 : 0;
}

static b32 fmtc_has_kw_prefix(Str s, Str kw) {
    if (s.len < kw.len) return 0;
    if (!mem_eq(s.data, kw.data, (usize)kw.len)) return 0;
    if (s.len == kw.len) return 1;
    return !fmtc_is_ident_ch(s.data[kw.len]);
}

static b32 fmtc_is_case_label(Str s) {
    if (fmtc_has_kw_prefix(s, STR("case")) && s.len > FMTC_CASE_KW_LEN) {
        for (isize i = FMTC_CASE_KW_LEN; i < s.len; ++i) {
            if (s.data[i] == ':') return 1;
            if (s.data[i] == ';' || s.data[i] == '{') return 0;
        }
    }
    if (fmtc_has_kw_prefix(s, STR("default"))) {
        isize i = FMTC_DEF_KW_LEN;
        while (i < s.len && (s.data[i] == ' ' || s.data[i] == '\t')) i++;
        if (i < s.len && s.data[i] == ':') return 1;
    }
    return 0;
}

static b32 fmtc_is_vis_label(Str s) {
    isize klen = 0;
    if (fmtc_has_kw_prefix(s, STR("public"))) klen = FMTC_PUB_KW_LEN;
    else if (fmtc_has_kw_prefix(s, STR("private"))) klen = FMTC_PRI_KW_LEN;
    else if (fmtc_has_kw_prefix(s, STR("protected"))) klen = FMTC_PRO_KW_LEN;
    else return 0;
    while (klen < s.len && (s.data[klen] == ' ' || s.data[klen] == '\t')) klen++;
    return (klen < s.len && s.data[klen] == ':') ? 1 : 0;
}

static b32 fmtc_starts_ctrl_stmt(Str s) {
    return (fmtc_has_kw_prefix(s, STR("if")) || fmtc_has_kw_prefix(s, STR("else")) ||
            fmtc_has_kw_prefix(s, STR("for")) || fmtc_has_kw_prefix(s, STR("while")) ||
            fmtc_has_kw_prefix(s, STR("do"))) ? 1 : 0;
}

static b32 fmtc_contains_switch(Str s) {
    for (isize i = 0; i + FMTC_SW_KW_LEN <= s.len; ++i) {
        if (i > 0 && fmtc_is_ident_ch(s.data[i - 1])) continue;
        if (mem_eq(s.data + i, "switch", (usize)FMTC_SW_KW_LEN)) {
            if (i + FMTC_SW_KW_LEN == s.len || !fmtc_is_ident_ch(s.data[i + FMTC_SW_KW_LEN])) return 1;
        }
    }
    return 0;
}

static b32 fmtc_bit_get(u64 mask, i32 depth) {
    if (depth < 0 || depth > FMTC_SWITCH_BITS) return 0;
    return ((mask & (1ull << (u32)depth)) != 0u) ? 1 : 0;
}

static u64 fmtc_bit_set(u64 mask, i32 depth) {
    if (depth < 0 || depth > FMTC_SWITCH_BITS) return mask;
    return mask | (1ull << (u32)depth);
}

static u64 fmtc_bit_clr(u64 mask, i32 depth) {
    if (depth < 0 || depth > FMTC_SWITCH_BITS) return mask;
    return mask & ~(1ull << (u32)depth);
}

static i32 fmtc_case_extra_indent(u64 case_mask, i32 brace_depth) {
    i32 extra = 0;
    for (i32 d = 1; d <= brace_depth && d <= FMTC_SWITCH_BITS; ++d) {
        if (fmtc_bit_get(case_mask, d)) extra++;
    }
    return extra;
}

static b32 fmtc_is_cpp_digit_sep(Str tr, isize i) {
    if (i <= 0 || i + 1 >= tr.len) return 0;
    return (fmtc_is_ident_ch(tr.data[i - 1]) && fmtc_is_ident_ch(tr.data[i + 1])) ? 1 : 0;
}

static b32 fmtc_rust_starts_char_lit(Str tr, isize i) {
    if (i + 2 >= tr.len) return 0;
    if (tr.data[i + 1] == '\\') return 1;
    if (tr.data[i + 2] == '\'') return 1;
    return 0;
}

static b32 fmtc_is_raw_delim_ch(u8 c) {
    return (c != ' ' && c != '\t' && c != '\\' && c != '(' && c != ')') ? 1 : 0;
}

static void fmtc_scan_bcmt_only(Str tr, b32 *io_bcmt) {
    for (isize i = 0; i + 1 < tr.len; ++i) {
        if (*io_bcmt) {
            if (tr.data[i] == '*' && tr.data[i + 1] == '/') {
                *io_bcmt = 0;
                i++;
            }
        } else if (tr.data[i] == '/' && tr.data[i + 1] == '*') {
            *io_bcmt = 1;
            i++;
        } else if (tr.data[i] == '/' && tr.data[i + 1] == '/') {
            break;
        }
    }
}

static b32 fmt_format_clike(Str src, SynLang lang, b32 use_spaces, i32 indent_w, FmtBuf *out) {
    i32 brace_depth = 0;
    i32 paren_depth = 0;
    b32 in_bcmt = 0;
    b32 in_preproc = 0;
    b32 in_bt = 0;
    b32 in_tquote = 0;
    b32 in_cs_verbatim = 0;
    i32 rust_raw_hashes = -1;
    b32 in_cpp_raw = 0;
    u8 cpp_raw_delim[FMTC_RAW_DELIM_CAP];
    isize cpp_raw_delim_len = 0;
    b32 pending_single = 0;
    u64 switch_mask = 0u;
    u64 case_mask = 0u;
    i32 blank_run = 0;
    b32 is_c_or_cpp = (lang == SYN_LANG_C || lang == SYN_LANG_CPP) ? 1 : 0;
    b32 has_bt = (lang == SYN_LANG_JS || lang == SYN_LANG_GO || lang == SYN_LANG_ODIN) ? 1 : 0;
    b32 has_tquote = (lang == SYN_LANG_JAVA || lang == SYN_LANG_CSHARP) ? 1 : 0;

    for (isize pos = 0; pos < src.len && !out->oom;) {
        Str raw = fmt_next_line(src, &pos);
        b32 in_ml_str = (in_bt || in_tquote || in_cs_verbatim || rust_raw_hashes >= 0 || in_cpp_raw) ? 1 : 0;
        if (in_ml_str) {
            fmt_buf_str(out, raw);
            fmt_buf_ch(out, '\n');
            blank_run = 0;
            for (isize i = 0; i < raw.len; ++i) {
                u8 ch = raw.data[i];
                if (in_bt) {
                    if (lang != SYN_LANG_GO && ch == '\\' && i + 1 < raw.len) i++;
                    else if (ch == '`') {
                        in_bt = 0;
                        break;
                    }
                } else if (in_tquote) {
                    if (ch == '\\' && i + 1 < raw.len) i++;
                    else if (ch == '"' && i + 2 < raw.len && raw.data[i + 1] == '"' && raw.data[i + 2] == '"') {
                        in_tquote = 0;
                        i += 2;
                        break;
                    }
                } else if (in_cs_verbatim) {
                    if (ch == '"') {
                        if (i + 1 < raw.len && raw.data[i + 1] == '"') i++;
                        else {
                            in_cs_verbatim = 0;
                            break;
                        }
                    }
                } else if (rust_raw_hashes >= 0) {
                    if (ch == '"') {
                        i32 h = 0;
                        while (i + 1 + h < raw.len && raw.data[i + 1 + h] == '#' && h < rust_raw_hashes) h++;
                        if (h == rust_raw_hashes) {
                            rust_raw_hashes = -1;
                            i += h;
                            break;
                        }
                    }
                } else if (in_cpp_raw) {
                    if (ch == ')' && i + 1 + cpp_raw_delim_len < raw.len &&
                        raw.data[i + 1 + cpp_raw_delim_len] == '"' &&
                        (cpp_raw_delim_len == 0 || mem_eq(raw.data + i + 1, cpp_raw_delim, (usize)cpp_raw_delim_len))) {
                        in_cpp_raw = 0;
                        i += 1 + cpp_raw_delim_len;
                        break;
                    }
                }
            }
            continue;
        }

        while (raw.len > 0 && (raw.data[raw.len - 1] == ' ' || raw.data[raw.len - 1] == '\t')) raw.len--;
        isize lead = 0;
        while (lead < raw.len && (raw.data[lead] == ' ' || raw.data[lead] == '\t')) lead++;
        Str tr = str_slice(raw, lead, raw.len);

        if (tr.len == 0) {
            if (!in_bcmt && !in_preproc) {
                blank_run++;
                if (blank_run <= 1 && out->len > 0) fmt_buf_ch(out, '\n');
                pending_single = 0;
            } else {
                fmt_buf_ch(out, '\n');
                if (in_preproc) in_preproc = 0;
            }
            continue;
        }
        blank_run = 0;

        isize scan_start = 0;
        b32 started_in_bcmt = in_bcmt;
        if (in_bcmt) {
            i32 c_ind = brace_depth + fmtc_case_extra_indent(case_mask, brace_depth);
            fmt_buf_indent(out, c_ind, use_spaces, indent_w);
            if (tr.data[0] == '*') fmt_buf_ch(out, ' ');
            fmt_buf_str(out, tr);
            fmt_buf_ch(out, '\n');
            b32 closed = 0;
            for (isize i = 0; i + 1 < tr.len; ++i) {
                if (tr.data[i] == '*' && tr.data[i + 1] == '/') {
                    in_bcmt = 0;
                    scan_start = i + 2;
                    closed = 1;
                    break;
                }
            }
            if (!closed) continue;
        }

        if (!started_in_bcmt && in_preproc) {
            fmt_buf_str(out, raw);
            fmt_buf_ch(out, '\n');
            fmtc_scan_bcmt_only(tr, &in_bcmt);
            in_preproc = (tr.data[tr.len - 1] == '\\') ? 1 : 0;
            continue;
        }

        if (!started_in_bcmt && is_c_or_cpp && tr.data[0] == '#') {
            fmt_buf_str(out, tr);
            fmt_buf_ch(out, '\n');
            fmtc_scan_bcmt_only(tr, &in_bcmt);
            in_preproc = (tr.data[tr.len - 1] == '\\') ? 1 : 0;
            continue;
        }

        i32 lead_close_braces = 0;
        if (!started_in_bcmt) {
            while (scan_start < tr.len) {
                u8 ch = tr.data[scan_start];
                if (ch == '}') {
                    lead_close_braces++;
                    scan_start++;
                } else if (ch == ' ' || ch == '\t') {
                    scan_start++;
                } else {
                    break;
                }
            }
            for (i32 k = 0; k < lead_close_braces; ++k) {
                case_mask = fmtc_bit_clr(case_mask, brace_depth);
                switch_mask = fmtc_bit_clr(switch_mask, brace_depth);
                if (brace_depth > 0) brace_depth--;
            }
            if (lead_close_braces > 0) pending_single = 0;
        }

        b32 is_case = started_in_bcmt ? 0 : fmtc_is_case_label(tr);
        b32 is_vis = started_in_bcmt ? 0 : fmtc_is_vis_label(tr);
        if (is_case) case_mask = fmtc_bit_clr(case_mask, brace_depth);

        if (!started_in_bcmt) {
            i32 line_ind = brace_depth + fmtc_case_extra_indent(case_mask, brace_depth);
            if (is_vis && line_ind > 0) line_ind--;
            if (paren_depth > 0) {
                if (tr.data[0] != ')' && tr.data[0] != ']') line_ind++;
            } else if (pending_single && tr.data[0] != '{') {
                line_ind++;
            }

            fmt_buf_indent(out, line_ind, use_spaces, indent_w);
            fmt_buf_str(out, tr);
            fmt_buf_ch(out, '\n');

            if (lang == SYN_LANG_ZIG && tr.len >= 2 && tr.data[0] == '\\' && tr.data[1] == '\\') {
                continue;
            }
        }

        b32 in_sq = 0, in_dq = 0;
        i32 line_open_b = 0;
        u8 last_code = 0;
        for (isize i = scan_start; i < tr.len; ++i) {
            u8 ch = tr.data[i];
            if (in_bcmt) {
                if (ch == '*' && i + 1 < tr.len && tr.data[i + 1] == '/') {
                    in_bcmt = 0;
                    i++;
                }
                continue;
            }
            if (in_bt) {
                if (lang != SYN_LANG_GO && ch == '\\' && i + 1 < tr.len) i++;
                else if (ch == '`') in_bt = 0;
                continue;
            }
            if (in_tquote) {
                if (ch == '\\' && i + 1 < tr.len) i++;
                else if (ch == '"' && i + 2 < tr.len && tr.data[i + 1] == '"' && tr.data[i + 2] == '"') {
                    in_tquote = 0;
                    i += 2;
                }
                continue;
            }
            if (in_cs_verbatim) {
                if (ch == '"') {
                    if (i + 1 < tr.len && tr.data[i + 1] == '"') i++;
                    else in_cs_verbatim = 0;
                }
                continue;
            }
            if (rust_raw_hashes >= 0) {
                if (ch == '"') {
                    i32 h = 0;
                    while (i + 1 + h < tr.len && tr.data[i + 1 + h] == '#' && h < rust_raw_hashes) h++;
                    if (h == rust_raw_hashes) {
                        rust_raw_hashes = -1;
                        i += h;
                    }
                }
                continue;
            }
            if (in_cpp_raw) {
                if (ch == ')' && i + 1 + cpp_raw_delim_len < tr.len &&
                    tr.data[i + 1 + cpp_raw_delim_len] == '"' &&
                    (cpp_raw_delim_len == 0 || mem_eq(tr.data + i + 1, cpp_raw_delim, (usize)cpp_raw_delim_len))) {
                    in_cpp_raw = 0;
                    i += 1 + cpp_raw_delim_len;
                }
                continue;
            }
            if (in_dq) {
                if (ch == '\\' && i + 1 < tr.len) i++;
                else if (ch == '"') in_dq = 0;
                continue;
            }
            if (in_sq) {
                if (ch == '\\' && i + 1 < tr.len) i++;
                else if (ch == '\'') in_sq = 0;
                continue;
            }
            if (ch == '/' && i + 1 < tr.len && tr.data[i + 1] == '/') break;
            if (ch == '/' && i + 1 < tr.len && tr.data[i + 1] == '*') {
                in_bcmt = 1;
                i++;
                continue;
            }
            if (has_bt && ch == '`') {
                in_bt = 1;
                last_code = ch;
                continue;
            }
            if (has_tquote && ch == '"' && i + 2 < tr.len && tr.data[i + 1] == '"' && tr.data[i + 2] == '"') {
                in_tquote = 1;
                i += 2;
                last_code = ch;
                continue;
            }
            if (lang == SYN_LANG_CSHARP && ch == '@' && i + 1 < tr.len && tr.data[i + 1] == '"') {
                in_cs_verbatim = 1;
                i++;
                last_code = '"';
                continue;
            }
            if (lang == SYN_LANG_RUST && ch == 'r' && (i == 0 || !fmtc_is_ident_ch(tr.data[i - 1]))) {
                isize j = i + 1;
                while (j < tr.len && tr.data[j] == '#') j++;
                if (j < tr.len && tr.data[j] == '"') {
                    rust_raw_hashes = (i32)(j - (i + 1));
                    i = j;
                    last_code = '"';
                    continue;
                }
            }
            if (lang == SYN_LANG_CPP && ch == 'R' && i + 1 < tr.len && tr.data[i + 1] == '"' &&
                (i == 0 || !fmtc_is_ident_ch(tr.data[i - 1]))) {
                isize j = i + 2;
                isize dlen = 0;
                while (j < tr.len && dlen < FMTC_RAW_DELIM_CAP && fmtc_is_raw_delim_ch(tr.data[j])) {
                    cpp_raw_delim[dlen++] = tr.data[j++];
                }
                if (j < tr.len && tr.data[j] == '(') {
                    cpp_raw_delim_len = dlen;
                    in_cpp_raw = 1;
                    i = j;
                    last_code = '"';
                    continue;
                }
            }
            if (ch == '"') {
                in_dq = 1;
                last_code = ch;
                continue;
            }
            if (ch == '\'') {
                if (is_c_or_cpp && fmtc_is_cpp_digit_sep(tr, i)) continue;
                if (lang == SYN_LANG_RUST && !fmtc_rust_starts_char_lit(tr, i)) continue;
                in_sq = 1;
                last_code = ch;
                continue;
            }
            if (ch != ' ' && ch != '\t') last_code = ch;
            if (ch == '{') {
                brace_depth++;
                line_open_b++;
                if (fmtc_contains_switch(tr)) switch_mask = fmtc_bit_set(switch_mask, brace_depth);
            } else if (ch == '}') {
                case_mask = fmtc_bit_clr(case_mask, brace_depth);
                switch_mask = fmtc_bit_clr(switch_mask, brace_depth);
                if (brace_depth > 0) brace_depth--;
            } else if (ch == '(' || ch == '[') {
                paren_depth++;
            } else if (ch == ')' || ch == ']') {
                if (paren_depth > 0) paren_depth--;
            }
        }

        if (is_case && fmtc_bit_get(switch_mask, brace_depth)) {
            case_mask = fmtc_bit_set(case_mask, brace_depth);
        } else if (is_case && line_open_b == 0) {
            case_mask = fmtc_bit_set(case_mask, brace_depth);
        }
        if (paren_depth == 0 && line_open_b == 0 && last_code != ';' && last_code != '{' &&
            last_code != '}' && last_code != ':' && last_code != ',' && fmtc_starts_ctrl_stmt(tr)) {
            pending_single = 1;
        } else if (paren_depth == 0) {
            pending_single = 0;
        }
    }
    return !out->oom;
}

static Str fmt_ext_from_tab(const NoteTab *tab) {
    if (tab && !tab->is_scratch && tab->path[0]) {
        Str p = str_from_cstr(tab->path);
        isize sep = IDX_NONE, dot = IDX_NONE;
        for (isize i = p.len - 1; i >= 0; --i) {
            if (p.data[i] == '/' || p.data[i] == '\\') {
                sep = i;
                break;
            }
            if (dot == IDX_NONE && p.data[i] == '.') dot = i;
        }
        if (dot > sep + 1 && dot + 1 < p.len) return str_slice(p, dot + 1, p.len);
    }
    static const struct { SynLang l; const char *e; } kMap[] = {
        { SYN_LANG_C, "c" },         { SYN_LANG_CPP, "cpp" },   { SYN_LANG_PYTHON, "py" },
        { SYN_LANG_RUST, "rs" },     { SYN_LANG_JS, "js" },     { SYN_LANG_SHELL, "sh" },
        { SYN_LANG_GO, "go" },       { SYN_LANG_JAVA, "java" }, { SYN_LANG_CSHARP, "cs" },
        { SYN_LANG_LUA, "lua" },     { SYN_LANG_ZIG, "zig" },   { SYN_LANG_ODIN, "odin" },
        { SYN_LANG_TOML, "toml" },   { SYN_LANG_INI, "ini" },   { SYN_LANG_GDSCRIPT, "gd" },
        { SYN_LANG_HASKELL, "hs" },
    };
    for (isize i = 0; tab && i < countof(kMap); ++i) {
        if (kMap[i].l == tab->lang) return str_from_cstr(kMap[i].e);
    }
    return STR_EMPTY;
}

static b32 fmt_find_external_cmd(const NoteApp *app, Str ext, char *out_cmd, isize cmd_cap) {
    if (!app || app->no_config || !app->config_dir[0] || ext.len <= 0 || !out_cmd || cmd_cap <= 0) return 0;
    out_cmd[0] = 0;
    ArenaTemp sc = scratch_begin(0, 0);
    char *path = arena_push_raw(sc.arena, char, PATH_CAP);
    cstr_fmt(path, PATH_CAP, "%s%stasks.ini", app->config_dir,
             cstr_find_last_char(app->config_dir, '\\') ? "\\" : "/");
    u8 *data = 0;
    isize len = 0;
    b32 found = 0;
    if (os_fs_read_file(path, FMT_INI_MAX_BYTES, &data, &len) && data && len > 0) {
        char want[FMT_EXT_CAP];
        cstr_fmt(want, (isize)sizeof(want), "format.%.*s", (i32)ext.len, ext.cdata);
        Str want_s = str_from_cstr(want);
        b32 in_match = 0;
        for (Str rem = str_make(data, len); rem.len > 0;) {
            Cut lc = str_cut(rem, '\n');
            Str line = str_trim(lc.head);
            rem = lc.ok ? lc.tail : STR_EMPTY;
            if (line.len == 0 || line.data[0] == '#' || line.data[0] == ';') continue;
            if (line.data[0] == '[' && line.data[line.len - 1] == ']') {
                in_match = str_eq_nocase(str_trim(str_slice(line, 1, line.len - 1)), want_s) ? 1 : 0;
                continue;
            }
            if (!in_match) continue;
            Cut kv = str_cut(line, '=');
            if (kv.ok && str_eq_nocase(str_trim(kv.head), STR("cmd"))) {
                cstr_copy(out_cmd, cmd_cap, str_trim(kv.tail));
                found = (out_cmd[0] != 0) ? 1 : 0;
                break;
            }
        }
    }
    os_mem_free(data);
    scratch_end(sc);
    return found;
}
