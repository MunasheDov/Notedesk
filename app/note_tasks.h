#pragma once

/*
 * app/note_tasks.h — Per-Filetype Run Commands (<config_dir>/tasks.ini),
 * Compiler Error Format-String Parser -> Sticky NoteOverlay Inlays,
 * Live output://task Buffer & External Shell Pipe (Pure C11).
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_xml.h"
#include "app/note_ui.h"
#include "app/note_plan9.h"
#include "app/note_console_ansi.h"

enum {
    NTASK_MAX_RULES = 48,     NTASK_EXT_CAP = 32,          NTASK_CMD_CAP = 512,        NTASK_FMT_CAP = 256,
    NTASK_INI_MAX_B = 128 * 1024, NTASK_DEF_TIMEOUT_MS = 10000, NTASK_MIN_TIMEOUT_MS = 250, NTASK_MAX_TIMEOUT_MS = 120000,
    NTASK_PIPE_TIMEOUT_MS = 15000, NTASK_OUT_MAX_B = 4 * 1024 * 1024, NTASK_READ_CHUNK = 4096, NTASK_SEL_MAX_B = 1024,
    NTASK_EXPAND_CAP = 4096,  NTASK_HDR_CAP = 1024,        NTASK_NUM_CAP = 24,         NTASK_POLL_SLICE_MS = 50,
    NTASK_EXIT_WAIT_MS = 200, NTASK_EXIT_STEP_MS = 10,     NTASK_SAME_SEC_WIN = 1,     NTASK_SH_ARGC = 4,
    NTASK_DRIVE_MIN = 3,      NTASK_RUST_ARROW_LEN = 4,    NTASK_SPAN_READ_CAP = 256,  NTASK_VAR_COUNT = 8,
    NTASK_SEV_HEAD_MAX = 28,
};
static const f64 NTASK_POLL_SEC        = 0.5;
static const f64 NTASK_MS_PER_SEC_F    = 1000.0;
static const f64 NTASK_TOAST_OK_SEC    = 2.0;
static const f64 NTASK_TOAST_INFO_SEC  = 2.8;
static const f64 NTASK_TOAST_ERR_SEC   = 2.8;

typedef struct { char ext[NTASK_EXT_CAP], cmd[NTASK_CMD_CAP], error_format[NTASK_FMT_CAP]; i32 timeout_ms; } NoteTaskRule;
typedef struct {
    NoteTaskRule rules[NTASK_MAX_RULES];
    i32          rule_count, last_exit_code, last_elapsed_ms;
    NoteIniWatch watch;
    b32          has_output;
} NoteTaskMgr;
typedef struct { Str filepath, file, filedir, filestem, fileext, sel; i64 line, col; } NoteTaskVars;
typedef struct { Str file, msg; i64 line, col; NoteOverlayKind kind; } NoteTaskDiag;
typedef u8 NoteTaskTokKind;
enum { NTASK_TOK_NONE = 0, NTASK_TOK_FILE = 1, NTASK_TOK_LINE = 2, NTASK_TOK_COL = 3, NTASK_TOK_SEV = 4, NTASK_TOK_MSG = 5 };

/* ---- Lifecycle & Config Loading (<config_dir>/tasks.ini) ---- */

void note_tasks_free(NoteApp *app) {
    if (!app || !app->task_mgr) return;
    NoteTaskMgr *mgr = (NoteTaskMgr *)app->task_mgr;
    os_mem_free(mgr);
    app->task_mgr = 0;
}
static NoteTaskMgr *ntask_ensure_mgr(NoteApp *app) {
    if (app && !app->task_mgr) app->task_mgr = os_mem_calloc(1, sizeof(NoteTaskMgr));
    return app ? (NoteTaskMgr *)app->task_mgr : 0;
}
static void note_tasks_parse_ini(NoteTaskMgr *mgr, Str ini) {
    if (!mgr) return;
    mem_zero(mgr->rules, sizeof(mgr->rules));
    mgr->rule_count = 0;
    ArenaTemp sc = scratch_begin(0, 0);
    NoteTaskRule *cur = arena_push(sc.arena, NoteTaskRule, 1);
    b32 in_sec = 0;
    for (Str rem = ini; rem.len > 0;) {
        Cut lc = str_cut(rem, '\n');
        Str line = str_trim(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        if (line.len == 0 || line.data[0] == '#' || line.data[0] == ';') continue;
        if (line.data[0] == '[' && line.data[line.len - 1] == ']') {
            if (in_sec && mgr->rule_count < NTASK_MAX_RULES && cur->ext[0] && cur->cmd[0]) mgr->rules[mgr->rule_count++] = *cur;
            mem_zero(cur, sizeof(*cur));
            Str sec = str_trim(str_slice(line, 1, line.len - 1));
            if (sec.len > 0 && sec.data[0] == '.') sec = str_slice(sec, 1, sec.len);
            in_sec = (sec.len > 0) ? 1 : 0;
            if (in_sec) cstr_copy(cur->ext, NTASK_EXT_CAP, sec);
            cur->timeout_ms = NTASK_DEF_TIMEOUT_MS;
            continue;
        }
        Cut kv = in_sec ? str_cut(line, '=') : (Cut){0};
        if (!kv.ok) continue;
        Str k = str_trim(kv.head), v = str_trim(kv.tail);
        i64 ms = 0;
        if (str_eq_nocase(k, STR("cmd"))) cstr_copy(cur->cmd, NTASK_CMD_CAP, v);
        else if (str_eq_nocase(k, STR("error_format")) || str_eq_nocase(k, STR("err_format"))) cstr_copy(cur->error_format, NTASK_FMT_CAP, v);
        else if (str_eq_nocase(k, STR("timeout_ms")) && str_parse_i64(v, &ms)) cur->timeout_ms = (i32)i64_clamp(NTASK_MIN_TIMEOUT_MS, ms, NTASK_MAX_TIMEOUT_MS);
    }
    if (in_sec && mgr->rule_count < NTASK_MAX_RULES && cur->ext[0] && cur->cmd[0]) mgr->rules[mgr->rule_count++] = *cur;
    scratch_end(sc);
}
static void ntask_clear_cb(void *ctx) { note_tasks_parse_ini((NoteTaskMgr *)ctx, STR_EMPTY); }
static void ntask_parse_cb(void *ctx, Str data) { note_tasks_parse_ini((NoteTaskMgr *)ctx, data); }
static void ntask_poll_reload(NoteApp *app, NoteTaskMgr *mgr) {
    if (!mgr) return;
    note_ini_watch_poll(app, &mgr->watch, "tasks.ini", NTASK_INI_MAX_B, NTASK_POLL_SEC,
                        NTASK_SAME_SEC_WIN, mgr, ntask_parse_cb, ntask_clear_cb);
}
static b32 ntask_find_rule(const NoteTaskMgr *mgr, Str ext, NoteTaskRule *out) {
    static const struct { const char *ext, *cmd, *fmt; } kDef[] = {
#ifdef _WIN32
        { "c",   "gcc -Wall -Wextra -x c \"$filepath\" -o \"%TEMP%\\nd_run.exe\" && \"%TEMP%\\nd_run.exe\"",
                 "$file:$line:$col: $sev: $msg" },
        { "cpp", "g++ -Wall -Wextra -x c++ \"$filepath\" -o \"%TEMP%\\nd_run.exe\" && \"%TEMP%\\nd_run.exe\"",
                 "$file:$line:$col: $sev: $msg" },
        { "rs",  "rustc \"$filepath\" -o \"%TEMP%\\nd_run.exe\" && \"%TEMP%\\nd_run.exe\"",
                 "$file:$line:$col: $sev: $msg" },
        { "py",  "where python >nul 2>&1 & if not errorlevel 1 (python \"$filepath\") else (where py >nul 2>&1 & if not errorlevel 1 (py \"$filepath\") else (python3 \"$filepath\"))",
                 "" },
#else
        { "c",   "cc -Wall -Wextra -x c \"$filepath\" -lm -o \"/tmp/nd_run_$$$$\" && \"/tmp/nd_run_$$$$\"; rc=$?; rm -f \"/tmp/nd_run_$$$$\"; exit $rc",
                 "$file:$line:$col: $sev: $msg" },
        { "cpp", "c++ -Wall -Wextra -x c++ \"$filepath\" -lm -o \"/tmp/nd_run_$$$$\" && \"/tmp/nd_run_$$$$\"; rc=$?; rm -f \"/tmp/nd_run_$$$$\"; exit $rc",
                 "$file:$line:$col: $sev: $msg" },
        { "rs",  "rustc \"$filepath\" -o \"/tmp/nd_run_$$$$\" && \"/tmp/nd_run_$$$$\"; rc=$?; rm -f \"/tmp/nd_run_$$$$\"; exit $rc",
                 "$file:$line:$col: $sev: $msg" },
        { "py",  "if command -v python3 >/dev/null 2>&1; then python3 \"$filepath\"; elif command -v python >/dev/null 2>&1; then python \"$filepath\"; else echo \"python3 or python not found on PATH\" >&2; exit 127; fi",
                 "" },
#endif
        { "sh",  "sh \"$filepath\"",                              "$file:$line: $msg" },
        { "js",  "node \"$filepath\"",                            "$file:$line:$col: $msg" },
        { "go",  "go run \"$filepath\"",                          "$file:$line:$col: $msg" },
    };
    if (!out) return 0;
    if (ext.len > 0 && ext.data[0] == '.') ext = str_slice(ext, 1, ext.len);
    i32 def_idx = IDX_NONE;
    for (i32 i = 0; mgr && i < mgr->rule_count; ++i) {
        Str re = str_from_cstr(mgr->rules[i].ext);
        if (ext.len > 0 && str_eq_nocase(re, ext)) return (*out = mgr->rules[i], 1);
        if (def_idx < 0 && str_eq_nocase(re, STR("default"))) def_idx = i;
    }
    Str norm = (str_eq_nocase(ext, STR("cc")) || str_eq_nocase(ext, STR("cxx"))) ? STR("cpp")
             : str_eq_nocase(ext, STR("mjs")) ? STR("js") : ext;
    for (isize i = 0; norm.len > 0 && i < countof(kDef); ++i) {
        if (!str_eq_nocase(norm, str_from_cstr(kDef[i].ext))) continue;
        mem_zero(out, sizeof(*out));
        cstr_copy_cstr(out->ext, NTASK_EXT_CAP, kDef[i].ext);
        cstr_copy_cstr(out->cmd, NTASK_CMD_CAP, kDef[i].cmd);
        cstr_copy_cstr(out->error_format, NTASK_FMT_CAP, kDef[i].fmt);
        out->timeout_ms = NTASK_DEF_TIMEOUT_MS;
        return 1;
    }
    return (mgr && def_idx >= 0) ? (*out = mgr->rules[def_idx], 1) : 0;
}

/* ---- Path Splitting & Template Variable Expansion ---- */

static void ntask_split_path(Str fp, Str *od, Str *of, Str *os, Str *oe) {
    isize sep = IDX_NONE, dot = IDX_NONE;
    for (isize i = fp.len - 1; i >= 0 && sep == IDX_NONE; --i) if (fp.data[i] == '/' || fp.data[i] == '\\') sep = i;
    Str dir = STR("."), file = fp;
    if (sep >= 0) {
        dir = (sep == 0) ? str_slice(fp, 0, 1)
            : (sep == 2 && fp.len >= NTASK_DRIVE_MIN && fp.data[1] == ':') ? str_slice(fp, 0, NTASK_DRIVE_MIN)
            : str_slice(fp, 0, sep);
        file = str_slice(fp, sep + 1, fp.len);
    }
    for (isize i = file.len - 1; i > 0 && dot == IDX_NONE; --i) if (file.data[i] == '.') dot = i;
    if (od) *od = dir;
    if (of) *of = file;
    if (os) *os = (dot > 0) ? str_slice(file, 0, dot) : file;
    if (oe) *oe = (dot > 0) ? str_slice(file, dot + 1, file.len) : STR_EMPTY;
}
static b32 ntask_is_ident(u8 c) { return ascii_is_alnum(c) || c == '_'; }
static b32 ntask_match_var(Str rem, Str name) {
    return (str_starts_with(rem, name) && (rem.len == name.len || !ntask_is_ident(rem.data[name.len]))) ? 1 : 0;
}
static void ntask_sb_shell_quote(StrBuf *sb, Str v) {
#ifdef _WIN32
    sb_char(sb, '"');
    for (isize i = 0; i < v.len; ++i) {
        u8 c = v.data[i];
        if (c == '\n' || c == '\r') continue;
        if (c == '"') sb_char(sb, '\\');
        sb_char(sb, (char)c);
    }
    sb_char(sb, '"');
#else
    sb_char(sb, '\'');
    for (isize i = 0; i < v.len; ++i) {
        u8 c = v.data[i];
        if (c == '\'') sb_str(sb, STR("'\\''"));
        else sb_char(sb, (char)c);
    }
    sb_char(sb, '\'');
#endif
}
static isize note_tasks_expand_vars(Str tpl, const NoteTaskVars *v, char *out, isize cap) {
    if (!out || cap <= 0) return 0;
    StrBuf sb = sb_from_buf(out, cap);
    if (!v || tpl.len <= 0) return 0;
    char ln_b[NTASK_NUM_CAP], col_b[NTASK_NUM_CAP];
    Str ln_s = str_make(ln_b, cstr_fmt(ln_b, NTASK_NUM_CAP, "%lld", (i64)i64_max(1, v->line)));
    Str col_s = str_make(col_b, cstr_fmt(col_b, NTASK_NUM_CAP, "%lld", (i64)i64_max(1, v->col)));
    Str sel_s = str_slice(v->sel, 0, isize_min(v->sel.len, NTASK_SEL_MAX_B));
    const Str kN[NTASK_VAR_COUNT] = { STR("$filepath"), STR("$filedir"), STR("$filestem"), STR("$fileext"), STR("$file"), STR("$line"), STR("$col"), STR("$sel") };
    const Str kV[NTASK_VAR_COUNT] = { v->filepath, v->filedir, v->filestem, v->fileext, v->file, ln_s, col_s, sel_s };
    for (isize i = 0; i < tpl.len;) {
        if (tpl.data[i] != '$') {
            sb_char(&sb, (char)tpl.data[i++]);
            continue;
        }
        Str rem = str_slice(tpl, i, tpl.len);
        b32 hit = 0;
        for (i32 k = 0; k < NTASK_VAR_COUNT && !hit; ++k) {
            if (!ntask_match_var(rem, kN[k])) continue;
            b32 is_num = (str_eq(kN[k], STR("$line")) || str_eq(kN[k], STR("$col"))) ? 1 : 0;
            if (is_num) {
                sb_str(&sb, kV[k]);
                i += kN[k].len;
            } else {
                b32 wrapped_dq = (i > 0 && tpl.data[i - 1] == '"' &&
                                  i + kN[k].len < tpl.len && tpl.data[i + kN[k].len] == '"') ? 1 : 0;
                if (wrapped_dq && sb.len > 0 && out[sb.len - 1] == '"') {
                    sb.len--;
                    out[sb.len] = 0;
                }
                ntask_sb_shell_quote(&sb, kV[k]);
                i += kN[k].len + (wrapped_dq ? 1 : 0);
            }
            hit = 1;
        }
        if (!hit) {
            sb_char(&sb, '$');
            i += (rem.len >= 2 && rem.data[1] == '$') ? 2 : 1;
        }
    }
    return sb.len;
}
static Str ntask_ext_from_lang(SynLang lang) {
    static const struct { SynLang l; const char *e; } kMap[] = {
        { SYN_LANG_C, "c" }, { SYN_LANG_CPP, "cpp" }, { SYN_LANG_PYTHON, "py" }, { SYN_LANG_RUST, "rs" },
        { SYN_LANG_GO, "go" }, { SYN_LANG_JS, "js" }, { SYN_LANG_SHELL, "sh" },
    };
    for (isize i = 0; i < countof(kMap); ++i) if (kMap[i].l == lang) return str_from_cstr(kMap[i].e);
    return STR_EMPTY;
}

/* ---- Compiler Error Format-String Parser & Built-in Matchers ---- */

static b32 ntask_sev_kind(Str s, b32 substr, NoteOverlayKind *out_kind) {
    static const struct { const char *w; NoteOverlayKind k; } kSev[] = {
        { "warn", OVL_WARN }, { "note", OVL_INFO }, { "info", OVL_INFO }, { "help", OVL_INFO },
        { "hint", OVL_INFO }, { "error", OVL_ERR }, { "fatal", OVL_ERR },
    };
    Str t = str_trim(s);
    for (isize i = 0; i < countof(kSev); ++i) {
        Str w = str_from_cstr(kSev[i].w);
        if (substr ? str_contains_nocase(t, w) : str_starts_with_nocase(t, w)) return (*out_kind = kSev[i].k, 1);
    }
    return (substr && str_contains_nocase(t, STR("err"))) ? (*out_kind = OVL_ERR, 1) : 0;
}
static b32 ntask_parse_uint_at(Str line, isize *io_pos, i64 *out_val) {
    isize p = *io_pos, s = p;
    while (p < line.len && ascii_is_digit(line.data[p])) p++;
    if (p == s || !str_parse_i64(str_slice(line, s, p), out_val) || *out_val <= 0) return 0;
    *io_pos = p;
    return 1;
}
static NoteTaskTokKind ntask_next_fmt_var(Str tpl, isize from, isize *out_pos, isize *out_len) {
    static const struct { const char *name; NoteTaskTokKind kind; } kVars[] = {
        { "$file", NTASK_TOK_FILE }, { "$line", NTASK_TOK_LINE }, { "$col", NTASK_TOK_COL },
        { "$sev", NTASK_TOK_SEV }, { "$msg", NTASK_TOK_MSG },
    };
    for (isize i = from; i < tpl.len; ++i) {
        if (tpl.data[i] != '$') continue;
        Str rem = str_slice(tpl, i, tpl.len);
        for (isize k = 0; k < countof(kVars); ++k) {
            Str vn = str_from_cstr(kVars[k].name);
            if (ntask_match_var(rem, vn)) return (*out_pos = i, *out_len = vn.len, kVars[k].kind);
        }
    }
    return (*out_pos = tpl.len, *out_len = 0, NTASK_TOK_NONE);
}
static b32 ntask_match_fmt_line(Str line, Str fmt_tpl, b32 strict_sev, NoteTaskDiag *out) {
    if (line.len <= 0 || fmt_tpl.len <= 0 || !out) return 0;
    NoteTaskDiag d = { .kind = OVL_ERR };
    b32 has_sev = 0;
    isize fi = 0, pos = 0;
    while (fi < fmt_tpl.len) {
        isize vp = 0, vl = 0;
        NoteTaskTokKind vk = ntask_next_fmt_var(fmt_tpl, fi, &vp, &vl);
        if (vp > fi) {
            Str lit = str_slice(fmt_tpl, fi, vp);
            if (!str_starts_with(str_slice(line, pos, line.len), lit)) return 0;
            pos += lit.len;
            fi = vp;
        }
        if (vk == NTASK_TOK_NONE) break;
        fi += vl;
        if (vk == NTASK_TOK_LINE || vk == NTASK_TOK_COL) {
            if (!ntask_parse_uint_at(line, &pos, vk == NTASK_TOK_LINE ? &d.line : &d.col)) return 0;
            continue;
        }
        isize cap_end = line.len;
        if (fi < fmt_tpl.len) {
            isize nvp = 0, nvl = 0;
            NoteTaskTokKind nvk = ntask_next_fmt_var(fmt_tpl, fi, &nvp, &nvl);
            if (nvp <= fi) return 0;
            Str sep = str_slice(fmt_tpl, fi, nvp);
            b32 num_next = (nvk == NTASK_TOK_LINE || nvk == NTASK_TOK_COL) ? 1 : 0;
            isize scan = (vk == NTASK_TOK_FILE && sep.data[0] == ':' && pos + NTASK_DRIVE_MIN <= line.len &&
                          ascii_is_alpha(line.data[pos]) && line.data[pos + 1] == ':') ? (pos + 2) : pos;
            cap_end = IDX_NONE;
            while (scan <= line.len - sep.len && cap_end < 0) {
                isize rel = str_find(str_slice(line, scan, line.len), sep);
                if (rel < 0) break;
                isize cand = scan + rel;
                if (!num_next || (cand + sep.len < line.len && ascii_is_digit(line.data[cand + sep.len]))) cap_end = cand;
                else scan = cand + 1;
            }
            if (cap_end < 0) return 0;
        }
        Str cap = str_trim(str_slice(line, pos, cap_end));
        pos = cap_end;
        if (vk == NTASK_TOK_FILE) d.file = cap;
        else if (vk == NTASK_TOK_MSG) d.msg = cap;
        else if (vk == NTASK_TOK_SEV) {
            if (strict_sev && (cap.len > NTASK_SEV_HEAD_MAX || !ntask_sev_kind(cap, 1, &d.kind))) return 0;
            if (!strict_sev) (void)ntask_sev_kind(cap, 1, &d.kind);
            has_sev = 1;
        }
    }
    if (pos != line.len || d.file.len <= 0 || d.line <= 0) return 0;
    if (!has_sev && d.msg.len > 0) (void)ntask_sev_kind(d.msg, 0, &d.kind);
    *out = d;
    return 1;
}
static b32 note_tasks_parse_diag_line(Str line, Str fmt_tpl, NoteTaskDiag *out) {
    static const char *const kBuiltins[] = {
        "File \"$file\", line $line, $msg", "File \"$file\", line $line",
        "$file($line,$col): $sev: $msg", "$file($line,$col): $msg", "$file($line): $sev: $msg", "$file($line): $msg",
        "$file:$line:$col: $sev: $msg", "$file:$line:$col: $msg", "$file:$line: $sev: $msg", "$file:$line: $msg", "$file:$line:$col",
    };
    if (!out || line.len <= 0) return 0;
    mem_zero(out, sizeof(*out));
    if (fmt_tpl.len > 0 && ntask_match_fmt_line(line, fmt_tpl, 0, out)) return 1;
    Str t = str_trim(line);
    if (str_starts_with(t, STR("--> "))) t = str_trim(str_slice(t, NTASK_RUST_ARROW_LEN, t.len));
    for (isize i = 0; i < countof(kBuiltins); ++i) if (ntask_match_fmt_line(t, str_from_cstr(kBuiltins[i]), 1, out)) return 1;
    return 0;
}

/* ---- Overlay Mapping & Insertion ---- */

static b32 ntask_path_eq_norm(Str a, Str b) {
    if (a.len != b.len) return 0;
    for (isize i = 0; i < a.len; ++i) {
        u8 ca = (a.data[i] == '\\') ? '/' : a.data[i], cb = (b.data[i] == '\\') ? '/' : b.data[i];
#ifdef _WIN32
        ca = ascii_lower(ca);
        cb = ascii_lower(cb);
#endif
        if (ca != cb) return 0;
    }
    return 1;
}
static i32 ntask_match_tabs(const NoteApp *app, Str diag_file, Str base_dir, i32 *out_tabs, i32 cap) {
    if (!app || !app->tabs || app->tab_count <= 0 || diag_file.len <= 0 || cap <= 0) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    Str rel = diag_file, wb = STR_EMPTY;
    while (rel.len >= 2 && rel.data[0] == '.' && (rel.data[1] == '/' || rel.data[1] == '\\')) rel = str_slice(rel, 2, rel.len);
    ntask_split_path(rel, 0, &wb, 0, 0);
    b32 is_abs = note_path_is_abs(rel);
    Str full = rel;
    if (!is_abs && base_dir.len > 0) {
        char *buf = arena_push_raw(sc.arena, char, PATH_CAP);
        b32 hs = (base_dir.data[base_dir.len - 1] == '/' || base_dir.data[base_dir.len - 1] == '\\');
        full = str_make(buf, cstr_fmt(buf, PATH_CAP, hs ? "%.*s%.*s" : "%.*s/%.*s", (i32)base_dir.len, base_dir.cdata, (i32)rel.len, rel.cdata));
    }
    i32 exact_n = 0, base_n = 0, base_tabs[NOTE_MAX_TABS];
    for (i32 ti = 0; ti < app->tab_count; ++ti) {
        const NoteTab *t = &app->tabs[ti];
        if (t->is_diff || t->is_virtual_doc) continue;
        if (t->path[0] && ntask_path_eq_norm(str_from_cstr(t->path), full) && exact_n < cap) out_tabs[exact_n++] = ti;
        Str tb = t->path[0] ? STR_EMPTY : str_from_cstr(t->display_title);
        if (t->path[0]) ntask_split_path(str_from_cstr(t->path), 0, &tb, 0, 0);
        if (tb.len > 0 && ntask_path_eq_norm(tb, wb) && base_n < cap) base_tabs[base_n++] = ti;
    }
    scratch_end(sc);
    if (exact_n > 0) return exact_n;
    if (base_n > 0) mem_copy(out_tabs, base_tabs, (usize)base_n * sizeof(i32));
    return base_n;
}
static i32 ntask_token_col_end(const NoteDoc *doc, i64 line_0, i32 col_start) {
    i64 ls = 0, le = 0;
    doc_line_bounds(doc, line_0, &ls, &le, 0);
    i64 max_c = i64_max(0, le - ls);
    if ((i64)col_start >= max_c) return col_start;
    u8 buf[NTASK_SPAN_READ_CAP];
    i64 got = doc_read_bytes(doc, ls + (i64)col_start, buf, i64_min(max_c - (i64)col_start, (i64)NTASK_SPAN_READ_CAP));
    i32 span = 1;
    if (got > 0 && ntask_is_ident(buf[0])) while ((i64)span < got && ntask_is_ident(buf[span])) span++;
    return col_start + span;
}
static void ntask_clear_tab_task_overlays(NoteApp *app, i32 tab_idx) {
    if (!app || !app->overlays || app->overlay_count <= 0 || tab_idx < 0) return;
    for (i32 i = app->overlay_count - 1; i >= 0; --i) {
        if (tab_h_to_idx0(app->overlays[i].tab) == tab_idx &&
            str_eq(str_from_cstr(app->overlays[i].author), STR("task"))) {
            (void)note_overlays_remove(app, i);
        }
    }
}
static i32 ntask_parse_errors_for_tab(NoteApp *app, i32 src_tab_idx, Str output, Str base_dir, Str fmt_tpl) {
    if (!app) return 0;
    if (!app->overlays && app->perm.cur) {
        app->overlays = arena_push(&app->perm, NoteOverlay, NOTE_MAX_OVERLAYS);
        app->overlay_count = 0;
        app->overlay_cur = overlay_h_nil();
    }
    if (!app->overlays) return 0;
    b32 cleared[NOTE_MAX_TABS];
    mem_zero(cleared, sizeof(cleared));
    if (src_tab_idx >= 0 && src_tab_idx < app->tab_count && src_tab_idx < NOTE_MAX_TABS) {
        ntask_clear_tab_task_overlays(app, src_tab_idx);
        cleared[src_tab_idx] = 1;
    }
    i32 inserted = 0;
    for (Str rem = output; rem.len > 0 && app->overlay_count < NOTE_MAX_OVERLAYS;) {
        Cut lc = str_cut(rem, '\n');
        Str line = lc.head;
        if (line.len > 0 && line.data[line.len - 1] == '\r') line.len--;
        rem = lc.ok ? lc.tail : STR_EMPTY;
        NoteTaskDiag d;
        if (!note_tasks_parse_diag_line(line, fmt_tpl, &d)) continue;
        if (d.msg.len == 0 && str_starts_with(str_trim(line), STR("File \""))) {
            for (Str pk = rem; pk.len > 0 && d.msg.len == 0;) {
                Cut pc = str_cut(pk, '\n');
                Str pl = str_trim(pc.head);
                pk = pc.ok ? pc.tail : STR_EMPTY;
                if (pl.len > 0 && str_starts_with(pl, STR("File \""))) break;
                if (pl.len > 0 && str_find(pl, STR(":")) > 0) d.msg = pl;
            }
        }
        i32 mtabs[NOTE_MAX_TABS], mt_n = ntask_match_tabs(app, d.file, base_dir, mtabs, NOTE_MAX_TABS);
        for (i32 mi = 0; mi < mt_n && app->overlay_count < NOTE_MAX_OVERLAYS; ++mi) {
            i32 ti = mtabs[mi];
            if (ti >= 0 && ti < NOTE_MAX_TABS && !cleared[ti]) {
                ntask_clear_tab_task_overlays(app, ti);
                cleared[ti] = 1;
            }
            const NoteTab *tab = &app->tabs[ti];
            i64 tot = doc_total_lines(&tab->doc), ln0 = i64_clamp(0, d.line - 1, (tot > 0) ? (tot - 1) : 0);
            i32 c0 = (d.col > 0) ? (i32)i64_max(0, d.col - 1) : 0;
            Str lbl = (d.msg.len > 0) ? d.msg : STR("diagnostic");
            b32 dup = 0;
            for (i32 oi = 0; oi < app->overlay_count && !dup; ++oi) {
                const NoteOverlay *ex = &app->overlays[oi];
                if (tab_h_to_idx0(ex->tab) == ti && ex->line == ln0 && ex->col_start == c0 && str_eq(str_from_cstr(ex->label), lbl)) dup = 1;
            }
            if (dup) continue;
            NoteOverlay *ov = &app->overlays[app->overlay_count++];
            mem_zero(ov, sizeof(*ov));
            ov->tab = tab_h_from_idx0(ti);
            ov->line = ln0;
            ov->col_start = c0;
            ov->col_end = (d.col > 0) ? ntask_token_col_end(&tab->doc, ln0, c0) : 0;
            ov->kind = d.kind;
            cstr_copy(ov->label, NOTE_OVL_LABEL_CAP, lbl);
            cstr_copy_cstr(ov->author, NOTE_OVL_AUTHOR_CAP, "task");
            note_overlays_sync_offsets(app, ov);
            inserted++;
        }
    }
    if (inserted > 0) app->fast_paint.valid = 0;
    return inserted;
}
i32 note_tasks_parse_errors_to_overlays(NoteApp *app, Str output, Str base_dir, Str fmt_tpl) {
    return ntask_parse_errors_for_tab(app, app ? app->active_tab : IDX_NONE, output, base_dir, fmt_tpl);
}

/* ---- Subprocess Execution & External Shell Pipe ---- */

static void ntask_drain_nb(OS_Subproc *sp, u8 *chunk, XmlBuf *ob) {
    for (isize g = os_subproc_read_avail(sp, chunk, NTASK_READ_CHUNK, 0); g > 0; g = os_subproc_read_avail(sp, chunk, NTASK_READ_CHUNK, 0)) {
        if (ob->len < NTASK_OUT_MAX_B) (void)xml_buf_append_raw(ob, str_make(chunk, isize_min(g, NTASK_OUT_MAX_B - ob->len)));
    }
}
static b32 ntask_exec_subproc(const char *cmd_cstr, const char *cwd_cstr, Str in_data, i32 timeout_ms,
                              XmlBuf *ob, i32 *out_exit, b32 *out_to, i32 *out_ms) {
    mem_zero(ob, sizeof(*ob));
    *out_exit = IDX_NONE;
    *out_to = *out_ms = 0;
    OS_Subproc sp = {0};
    f64 t0 = os_now_sec();
#ifdef _WIN32
    const char *sh = "cmd.exe", *flag = "/C";
#else
    const char *sh = "/bin/sh", *flag = "-c";
#endif
    const char *argv[NTASK_SH_ARGC] = { sh, flag, cmd_cstr, 0 };
    if (!os_subproc_spawn_ex(sh, argv, cwd_cstr, &sp)) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *chunk = arena_push_raw(sc.arena, u8, NTASK_READ_CHUNK);
    for (isize wp = 0; wp < in_data.len;) {
        i32 rem = timeout_ms - (i32)((os_now_sec() - t0) * NTASK_MS_PER_SEC_F);
        if (rem <= 0 && (*out_to = 1)) break;
        isize n = isize_min(in_data.len - wp, (isize)NTASK_READ_CHUNK);
        if (!os_subproc_write_all(&sp, in_data.data + wp, n, rem)) break;
        wp += n;
        ntask_drain_nb(&sp, chunk, ob);
    }
    os_subproc_close_stdin(&sp);
    i32 exit_code = IDX_NONE;
    while (!*out_to) {
        i32 rem = timeout_ms - (i32)((os_now_sec() - t0) * NTASK_MS_PER_SEC_F);
        if (rem <= 0 && (*out_to = 1)) break;
        isize got = os_subproc_read_avail(&sp, chunk, NTASK_READ_CHUNK, i32_min(rem, NTASK_POLL_SLICE_MS));
        if (got > 0 && ob->len < NTASK_OUT_MAX_B) (void)xml_buf_append_raw(ob, str_make(chunk, isize_min(got, NTASK_OUT_MAX_B - ob->len)));
        else if (got < 0) break;
        else if (got == 0 && !os_subproc_is_alive(&sp, &exit_code)) {
            ntask_drain_nb(&sp, chunk, ob);
            break;
        }
    }
    for (i32 w = 0; !*out_to && os_subproc_is_alive(&sp, &exit_code) && w < NTASK_EXIT_WAIT_MS; w += NTASK_EXIT_STEP_MS) (void)os_subproc_read_avail(&sp, chunk, NTASK_READ_CHUNK, NTASK_EXIT_STEP_MS);
    os_subproc_kill(&sp);
    *out_ms = i32_max(0, (i32)((os_now_sec() - t0) * NTASK_MS_PER_SEC_F));
    *out_exit = exit_code;
    scratch_end(sc);
    return 1;
}
b32 note_tasks_external_pipe(NoteApp *app, Str shell_cmd, Str in_data,
                             Arena *out_arena, Str *out_data, char *err, isize err_cap) {
    if (out_data) *out_data = STR_EMPTY;
    Str cmd = str_trim(shell_cmd);
    if (cmd.len <= 0 || !out_arena || !out_data) return (err && err_cap > 0) ? (cstr_copy_cstr(err, err_cap, "Pipe: invalid command"), 0) : 0;
    ArenaTemp sc = scratch_begin(0, 0);
    const char *cwd_c = 0;
    NoteTab *tab = app ? note_app_active_tab(app) : 0;
    if (tab && !tab->is_diff && !tab->is_scratch && !tab->is_virtual_doc && tab->path[0]) {
        Str dir = STR_EMPTY;
        ntask_split_path(str_from_cstr(tab->path), &dir, 0, 0, 0);
        if (dir.len > 0) cwd_c = str_to_cstr(sc.arena, dir);
    }
    XmlBuf ob = {0};
    i32 exit_code = IDX_NONE, ms = 0;
    b32 timed_out = 0;
    b32 ok = ntask_exec_subproc(str_to_cstr(sc.arena, cmd), cwd_c, in_data, NTASK_PIPE_TIMEOUT_MS, &ob, &exit_code, &timed_out, &ms);
    scratch_end(sc);
    if (!ok || timed_out || exit_code != 0) {
        if (err && err_cap > 0) (void)(!ok ? cstr_copy_cstr(err, err_cap, "Pipe: failed to launch shell")
                                           : timed_out ? cstr_copy_cstr(err, err_cap, "Pipe: command timed out")
                                                       : cstr_fmt(err, err_cap, "Pipe: exited with code %d", exit_code));
        xml_buf_free(&ob);
        return 0;
    }
    u8 *dst = arena_push_raw(out_arena, u8, ob.len + 1);
    if (ob.len > 0 && ob.data) mem_copy(dst, ob.data, (usize)ob.len);
    dst[ob.len] = 0;
    *out_data = str_make(dst, ob.len);
    xml_buf_free(&ob);
    return 1;
}

/* ---- Virtual output://task Buffer & Task Execution ---- */

static void ntask_format_output_uri(u64 tab_uid, char *out, isize cap) {
    cstr_fmt(out, cap, "output://task/%llu", tab_uid);
}
static b32 ntask_write_output_tab(NoteApp *app, u64 src_uid, Str src_label, Str text, b32 switch_to) {
    if (!app || !app->tabs) return 0;
    char uri_buf[NOTE_TITLE_CAP];
    ntask_format_output_uri(src_uid, uri_buf, (isize)sizeof(uri_buf));
    Str uri_s = str_from_cstr(uri_buf);
    i32 ti = IDX_NONE;
    for (i32 i = 0; i < app->tab_count && ti == IDX_NONE; ++i) {
        if (app->tabs[i].is_virtual_doc && str_eq_nocase(str_from_cstr(app->tabs[i].virtual_uri), uri_s)) ti = i;
    }
    ti = (ti < 0) ? note_app_new_scratch_tab(app, switch_to) : ti;
    if (ti < 0 || ti >= app->tab_count) return 0;
    if (switch_to) app->active_tab = ti;
    NoteTab *tab = &app->tabs[ti];
    note_tab_free_md_caches(tab);
    note_tab_free_md_tbl_edit(tab);
    note_tab_free_syn_cache(tab);
    note_tab_free_json_tree(tab);
    note_tab_free_table_state(tab);
    note_bookmarks_free(tab);
    note_asset_store_free(&tab->assets);
    note_sheet_book_free(&tab->sheets);
    doc_set_text_mem(&tab->doc, text);
    tab->is_virtual_doc = tab->lang_manual = 1;
    tab->is_scratch = tab->scratch_has_file = tab->doc_mode_manual = tab->custom_lang_id = 0;
    tab->md_wysiwyg = tab->word_mode = tab->hex_mode = tab->doc.dirty = tab->doc.has_sel = 0;
    tab->scratch_dirty_since = 0.0;
    tab->path[0] = 0;
    cstr_copy(tab->virtual_uri, (isize)sizeof(tab->virtual_uri), uri_s);
    if (src_label.len > 0) {
        cstr_fmt(tab->display_title, (isize)sizeof(tab->display_title), "Output: %.*s", (i32)src_label.len, src_label.cdata);
    } else {
        cstr_copy_cstr(tab->display_title, (isize)sizeof(tab->display_title), "Task Output");
    }
    tab->lang = SYN_LANG_PLAIN;
    tab->doc_mode = NOTE_MODE_PLAIN;
    tab->doc.cursor = tab->doc.sel_anchor = tab->top_line = 0;
    tab->top_subrow = tab->scroll_x = tab->max_scroll_valid = 0;
    tab->scroll_px_off = tab->scroll_rem_px = tab->scroll_vel_px = 0.0f;
    note_tab_sync_view_id(tab);
    if (switch_to) note_app_sync_window_title(app);
    if (switch_to) app->focus = FOCUS_EDITOR;
    app->fast_paint.valid = 0;
    return 1;
}
static void ntask_feedback(NoteApp *app, i32 tab_idx, const char *status, const char *toast, u8 kind, f64 hold_sec, f64 now_sec) {
    if (!app) return;
    if (status && status[0]) note_app_set_status(app, status);
    if (toast && toast[0] && tab_idx >= 0 && tab_idx < app->tab_count) {
        note_app_show_toast_ex(app, tab_idx, toast, kind, hold_sec, now_sec);
    }
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
}
b32 note_tasks_open_output(NoteApp *app) {
    if (!app) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    const NoteConsoleChan *ch = ncon_active_chan(app);
    u64 uid = ch ? ch->tab_uid : 0u;
    Str lbl = ch ? ncon_chan_label(app, ch) : STR_EMPTY;
    Str body = note_console_get_text(app, sc.arena);
    if (body.len <= 0) {
        body = STR("No task output yet. Press Ctrl+F5 or Shift+F5 to run the file task.\n"
                   "To configure tasks, open Tools > Configure File Tasks...\n");
    }
    b32 ok = ntask_write_output_tab(app, uid, lbl, body, 1);
    scratch_end(sc);
    if (ok && app->popover != POP_NONE) note_app_close_popover(app, 0);
    return ok;
}
b32 note_tasks_open_config(NoteApp *app) {
    static const char kStarterIni[] =
        "# NoteDesk File Tasks (Ctrl+F5 / Shift+F5) & External Formatters (Shift+Alt+F)\n"
        "# Save this file to apply changes immediately — no restart needed.\n"
        "#\n"
        "# Built-in defaults already exist for: c, cpp/cc/cxx, py, sh, js/mjs, go, rs.\n"
        "# Add a [ext] section below to override a built-in or support a new filetype.\n"
        "# Add a [default] section as a fallback for any extension without a rule.\n"
        "#\n"
        "# Template variables for cmd:\n"
        "#   $filepath  Full path to the active file\n"
        "#   $file      Filename with extension\n"
        "#   $filedir   Parent directory (also the default working directory)\n"
        "#   $filestem  Filename without extension\n"
        "#   $fileext   Extension without leading dot\n"
        "#   $line      Current cursor line (1-based)\n"
        "#   $col       Current cursor column (1-based)\n"
        "#   $sel       Selected text (up to 1024 bytes)\n"
        "#\n"
        "# Optional keys per section:\n"
        "#   error_format = $file:$line:$col: $sev: $msg   (attaches inline diagnostics)\n"
        "#   timeout_ms   = 10000                          (250..120000 ms)\n"
        "#\n"
        "# Examples (uncomment to enable):\n"
        "# [py]   (built-in auto-tries python3 / python / py)\n"
        "# cmd = python3 \"$filepath\"\n"
        "# timeout_ms = 15000\n"
        "#\n"
        "# [c]\n"
        "# cmd = cc -Wall -Wextra -fsyntax-only \"$filepath\"\n"
        "# error_format = $file:$line:$col: $sev: $msg\n"
        "#\n"
        "# [md]\n"
        "# cmd = wc -w \"$filepath\"\n"
        "#\n"
        "# [default]\n"
        "# cmd = echo \"Running $file ($filepath)\"\n"
        "#\n"
        "# Optional external formatter pipes for Shift+Alt+F (reads stdin, writes stdout):\n"
        "# [format.py]\n"
        "# cmd = black -q -\n";
    if (!app) return 0;
    if (app->no_config || !app->config_dir[0]) {
        ntask_feedback(app, app->active_tab,
                       "Tasks config unavailable (--no-config)",
                       "Tasks config disabled (--no-config)", NOTE_TOAST_INFO, NTASK_TOAST_INFO_SEC, app->last_time_sec);
        return 0;
    }
    ArenaTemp sc = scratch_begin(0, 0);
    char *path = arena_push_raw(sc.arena, char, PATH_CAP);
    const char *sep = cstr_find_last_char(app->config_dir, '\\') ? "\\" : "/";
    cstr_fmt(path, PATH_CAP, "%s%stasks.ini", app->config_dir, sep);
    os_fs_mkdir_p(app->config_dir);
    b32 created = 0;
    b32 is_dir = 0;
    if (!os_fs_stat(path, 0, 0, &is_dir)) {
        Str tpl = STR(kStarterIni);
        if (!os_fs_write_file_atomic(path, tpl.data, tpl.len)) {
            ntask_feedback(app, app->active_tab,
                           "Could not create tasks.ini (check config folder permissions)",
                           "Could not create tasks.ini", NOTE_TOAST_ERR, NTASK_TOAST_ERR_SEC, app->last_time_sec);
            scratch_end(sc);
            return 0;
        }
        created = 1;
    }
    if (app->popover != POP_NONE) note_app_close_popover(app, 0);
    b32 ok = note_app_open_path(app, path, 0);
    scratch_end(sc);
    if (ok) {
        ntask_feedback(app, app->active_tab,
                       created ? "Created tasks.ini \xE2\x80\x94 edit & save to configure file tasks"
                               : "Opened tasks.ini \xE2\x80\x94 save to apply changes immediately",
                       created ? "Created tasks.ini (save to apply)" : "Opened tasks.ini",
                       NOTE_TOAST_OK, NTASK_TOAST_OK_SEC, app->last_time_sec);
    } else {
        ntask_feedback(app, app->active_tab,
                       "Could not open tasks.ini",
                       "Could not open tasks.ini", NOTE_TOAST_ERR, NTASK_TOAST_ERR_SEC, app->last_time_sec);
    }
    return ok;
}
static void ntask_refresh_live_output_tab(NoteApp *app, Arena *a, u64 src_uid, Str src_label) {
    if (!app || !app->tabs) return;
    char uri_buf[NOTE_TITLE_CAP];
    ntask_format_output_uri(src_uid, uri_buf, (isize)sizeof(uri_buf));
    Str uri_s = str_from_cstr(uri_buf);
    for (i32 ti = 0; ti < app->tab_count; ++ti) {
        if (app->tabs[ti].is_virtual_doc && str_eq_nocase(str_from_cstr(app->tabs[ti].virtual_uri), uri_s)) {
            Str txt = note_console_get_text_for_uid(app, src_uid, a);
            (void)ntask_write_output_tab(app, src_uid, src_label, txt, 0);
            break;
        }
    }
}
static b32 ntask_run_internal(NoteApp *app, NoteTab *tab, Str cmd_tpl, Str err_fmt, i32 timeout_ms, f64 now_sec) {
    NoteTaskMgr *mgr = (app && tab && !tab->is_diff && cmd_tpl.len > 0) ? ntask_ensure_mgr(app) : 0;
    if (!mgr) return 0;
    i32 tab_idx = note_app_find_tab_by_uid(app, tab->tab_uid);
    if (tab_idx < 0) tab_idx = app->active_tab;
    if (tab->is_scratch && tab->path[0] && (tab->doc.dirty || !tab->scratch_has_file)) {
        note_app_flush_scratches_and_undo(app, now_sec, 1);
    } else if (!tab->is_scratch && !tab->is_virtual_doc && tab->path[0] && tab->doc.dirty &&
               os_fs_stat(tab->path, 0, 0, 0)) {
        (void)note_app_save_tab(app, tab_idx, 0);
    }
    ArenaTemp sc = scratch_begin(0, 0);
    NoteTaskVars v = { .filepath = tab->path[0] ? str_from_cstr(tab->path) : str_from_cstr(tab->display_title) };
    ntask_split_path(v.filepath, &v.filedir, &v.file, &v.filestem, &v.fileext);
    if (tab->is_scratch || v.fileext.len == 0) {
        Str le = ntask_ext_from_lang(tab->lang);
        if (le.len > 0) v.fileext = le;
    }
    i64 ln0 = doc_line_from_offset(&tab->doc, tab->doc.cursor), ls = 0, slo = 0, shi = 0;
    doc_line_bounds(&tab->doc, ln0, &ls, 0, 0);
    v.line = ln0 + 1;
    v.col = (tab->doc.cursor - ls) + 1;
    if (doc_sel_range(&tab->doc, &slo, &shi) && shi > slo) {
        i64 slen = i64_min(shi - slo, (i64)NTASK_SEL_MAX_B);
        u8 *sbuf = arena_push_raw(sc.arena, u8, (isize)slen + 1);
        i64 got = doc_read_bytes(&tab->doc, slo, sbuf, slen);
        sbuf[got] = 0;
        v.sel = str_make(sbuf, (isize)got);
    }
    char *exp = arena_push_raw(sc.arena, char, NTASK_EXPAND_CAP);
    const char *cwd_c = (v.filedir.len > 0 && !tab->is_scratch) ? str_to_cstr(sc.arena, v.filedir) : 0;
    XmlBuf raw = {0};
    i32 exit_code = IDX_NONE, ms = 0;
    b32 timed_out = 0;
    isize exp_len = note_tasks_expand_vars(cmd_tpl, &v, exp, NTASK_EXPAND_CAP);
    if (exp_len <= 0 || !ntask_exec_subproc(exp, cwd_c, STR_EMPTY, timeout_ms, &raw, &exit_code, &timed_out, &ms)) {
        const char *emsg = (exp_len > 0) ? "Task: failed to spawn shell" : "Task: empty command";
        scratch_end(sc);
        xml_buf_free(&raw);
        ntask_feedback(app, app->active_tab, emsg, emsg, NOTE_TOAST_ERR, NTASK_TOAST_ERR_SEC, now_sec);
        return 0;
    }
    Str raw_s = str_make(raw.data, raw.len);
    Str clean_s = (raw.len > 0) ? note_console_strip_ansi(sc.arena, raw_s) : STR_EMPTY;
    mgr->last_exit_code = exit_code;
    mgr->last_elapsed_ms = ms;
    mgr->has_output = 1;
    i32 diag_n = ntask_parse_errors_for_tab(app, tab_idx, clean_s, v.filedir, err_fmt);
    i32 first_diag = (diag_n > 0) ? i32_max(0, app->overlay_count - diag_n) : IDX_NONE;
    b32 auto_open_con = (raw.len > 0 || exit_code != 0 || timed_out) ? 1 : 0;
    Str tab_lbl = ncon_tab_display_label(tab);
    note_console_record_run_for_tab(app, tab->tab_uid, tab_lbl, str_from_cstr(exp),
                                    cwd_c ? str_from_cstr(cwd_c) : STR("."),
                                    raw_s, exit_code, timed_out, ms, diag_n, auto_open_con, now_sec);
    ntask_refresh_live_output_tab(app, sc.arena, tab->tab_uid, tab_lbl);
    char *toast_b = arena_push_raw(sc.arena, char, NOTE_TITLE_CAP);
    if (diag_n > 0 && first_diag >= 0) {
        (void)note_overlays_goto(app, first_diag);
        note_app_set_status_fmt(app, "Task exit %d (%d ms, %d %s \xE2\x80\x94 Alt+] to jump)",
                                exit_code, ms, diag_n, diag_n == 1 ? "diagnostic" : "diagnostics");
        cstr_fmt(toast_b, NOTE_TITLE_CAP, "Task: %d %s (Alt+] next)",
                 diag_n, diag_n == 1 ? "diagnostic" : "diagnostics");
        ntask_feedback(app, app->active_tab, 0, toast_b, NOTE_TOAST_ERR, NTASK_TOAST_ERR_SEC, now_sec);
    } else if (timed_out) {
        note_app_set_status_fmt(app, "Task timed out after %d ms", ms);
        cstr_fmt(toast_b, NOTE_TITLE_CAP, "Task timed out (%d ms)", ms);
        ntask_feedback(app, app->active_tab, 0, toast_b, NOTE_TOAST_ERR, NTASK_TOAST_ERR_SEC, now_sec);
    } else if (exit_code == 0) {
        note_app_set_status_fmt(app, "Task passed (exit 0, %d ms)", ms);
        cstr_fmt(toast_b, NOTE_TITLE_CAP, "Task passed (%d ms)", ms);
        ntask_feedback(app, app->active_tab, 0, toast_b, NOTE_TOAST_OK, NTASK_TOAST_OK_SEC, now_sec);
    } else {
        note_app_set_status_fmt(app, "Task failed (exit %d, %d ms)", exit_code, ms);
        cstr_fmt(toast_b, NOTE_TITLE_CAP, "Task failed (exit %d, %d ms)", exit_code, ms);
        ntask_feedback(app, app->active_tab, 0, toast_b, NOTE_TOAST_ERR, NTASK_TOAST_ERR_SEC, now_sec);
    }
    xml_buf_free(&raw);
    scratch_end(sc);
    return 1;
}
static b32 ntask_rerun_detached(NoteApp *app, const NoteConsoleChan *chan, f64 now_sec) {
    if (!app || !chan || !chan->last_cmd[0]) return 0;
    NoteTaskMgr *mgr = ntask_ensure_mgr(app);
    if (!mgr) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    const char *cwd_c = (chan->last_cwd[0] && !cstr_eq(chan->last_cwd, ".")) ? chan->last_cwd : 0;
    XmlBuf raw = {0};
    i32 exit_code = IDX_NONE, ms = 0;
    b32 timed_out = 0;
    if (!ntask_exec_subproc(chan->last_cmd, cwd_c, STR_EMPTY, NTASK_DEF_TIMEOUT_MS, &raw, &exit_code, &timed_out, &ms)) {
        scratch_end(sc);
        xml_buf_free(&raw);
        ntask_feedback(app, app->active_tab, "Task: failed to spawn shell", "Task: failed to spawn shell",
                       NOTE_TOAST_ERR, NTASK_TOAST_ERR_SEC, now_sec);
        return 0;
    }
    Str raw_s = str_make(raw.data, raw.len);
    Str clean_s = (raw.len > 0) ? note_console_strip_ansi(sc.arena, raw_s) : STR_EMPTY;
    mgr->last_exit_code = exit_code;
    mgr->last_elapsed_ms = ms;
    mgr->has_output = 1;
    i32 diag_n = ntask_parse_errors_for_tab(app, IDX_NONE, clean_s, cwd_c ? str_from_cstr(cwd_c) : STR("."), STR_EMPTY);
    u64 uid = chan->tab_uid;
    Str lbl = chan->tab_label[0] ? str_from_cstr(chan->tab_label) : STR("Console");
    note_console_record_run_for_tab(app, uid, lbl, str_from_cstr(chan->last_cmd),
                                    cwd_c ? str_from_cstr(cwd_c) : STR("."),
                                    raw_s, exit_code, timed_out, ms, diag_n, 1, now_sec);
    ntask_refresh_live_output_tab(app, sc.arena, uid, lbl);
    xml_buf_free(&raw);
    scratch_end(sc);
    return 1;
}
static NoteTab *ntask_runnable_tab(NoteApp *app, f64 now_sec) {
    NoteTab *tab = app ? note_app_active_tab(app) : 0;
    if (!tab || tab->is_diff || tab->is_virtual_doc) {
        ntask_feedback(app, app ? app->active_tab : IDX_NONE,
                       "Run File Task: open a file tab first",
                       "Cannot run task on this tab", NOTE_TOAST_INFO, NTASK_TOAST_INFO_SEC, now_sec);
        return 0;
    }
    return tab;
}
static Str ntask_tab_task_ext(const NoteTab *tab) {
    if (!tab) return STR_EMPTY;
    Str ext = STR_EMPTY;
    if (tab->lang_manual) {
        ext = ntask_ext_from_lang(tab->lang);
        if (ext.len > 0) return ext;
    }
    if (!tab->is_scratch && tab->path[0]) ntask_split_path(str_from_cstr(tab->path), 0, 0, 0, &ext);
    if (ext.len == 0) ext = ntask_ext_from_lang(tab->lang);
    if (ext.len == 0 && tab->path[0]) ntask_split_path(str_from_cstr(tab->path), 0, 0, 0, &ext);
    return ext;
}
b32 note_tasks_lookup_for_tab(NoteApp *app, const NoteTab *tab, char *out_ext, isize ext_cap,
                              char *out_cmd, isize cmd_cap) {
    if (!app || !tab) return 0;
    NoteTaskMgr *mgr = ntask_ensure_mgr(app);
    if (!mgr) return 0;
    Str ext = ntask_tab_task_ext(tab);
    ArenaTemp sc = scratch_begin(0, 0);
    NoteTaskRule *rule = arena_push(sc.arena, NoteTaskRule, 1);
    b32 ok = ntask_find_rule(mgr, ext, rule);
    if (ok) {
        if (out_ext && ext_cap > 0) cstr_copy_cstr(out_ext, ext_cap, rule->ext);
        if (out_cmd && cmd_cap > 0) cstr_copy_cstr(out_cmd, cmd_cap, rule->cmd);
    }
    scratch_end(sc);
    return ok;
}
static b32 ntask_run_for_tab(NoteApp *app, NoteTab *tab, f64 now_sec) {
    if (!app || !tab || tab->is_diff || tab->is_virtual_doc) return 0;
    NoteTaskMgr *mgr = ntask_ensure_mgr(app);
    if (!mgr) return 0;
    ntask_poll_reload(app, mgr);
    Str ext = ntask_tab_task_ext(tab);
    ArenaTemp sc = scratch_begin(0, 0);
    NoteTaskRule *rule = arena_push(sc.arena, NoteTaskRule, 1);
    b32 ok = 0;
    if (ntask_find_rule(mgr, ext, rule)) {
        ok = ntask_run_internal(app, tab, str_from_cstr(rule->cmd), str_from_cstr(rule->error_format), rule->timeout_ms, now_sec);
    } else {
        char *st_b = arena_push_raw(sc.arena, char, NOTE_STATUS_CAP);
        char *tb = arena_push_raw(sc.arena, char, NOTE_TITLE_CAP);
        if (ext.len > 0) {
            cstr_fmt(st_b, NOTE_STATUS_CAP, "No task for .%.*s \xE2\x80\x94 open Tools > Configure File Tasks (tasks.ini)",
                     (i32)ext.len, ext.cdata);
            cstr_fmt(tb, NOTE_TITLE_CAP, "No task for .%.*s (Tools > Configure File Tasks)",
                     (i32)ext.len, ext.cdata);
        } else {
            cstr_copy_cstr(st_b, NOTE_STATUS_CAP, "No task for this filetype \xE2\x80\x94 open Tools > Configure File Tasks (tasks.ini)");
            cstr_copy_cstr(tb, NOTE_TITLE_CAP, "No task configured (Tools > Configure File Tasks)");
        }
        ntask_feedback(app, app->active_tab, st_b, tb, NOTE_TOAST_INFO, NTASK_TOAST_INFO_SEC, now_sec);
    }
    scratch_end(sc);
    return ok;
}
b32 note_tasks_run_cmd(NoteApp *app, Str cmd_tpl, Str err_fmt, f64 now_sec) {
    NoteTab *tab = ntask_runnable_tab(app, now_sec);
    return tab ? ntask_run_internal(app, tab, cmd_tpl, err_fmt, NTASK_DEF_TIMEOUT_MS, now_sec) : 0;
}
b32 note_tasks_run_active(NoteApp *app, f64 now_sec) {
    NoteTab *tab = ntask_runnable_tab(app, now_sec);
    return tab ? ntask_run_for_tab(app, tab, now_sec) : 0;
}
