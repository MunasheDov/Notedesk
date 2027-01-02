#pragma once

/*
 * app/note_plan9.h — Plan 9 Plumber (<config_dir>/plumbing.ini) & | Text-Filter Pipe (Pure C11).
 * Regex Ctrl+Click router via base/base_regex.h + atomic 1-undo-step freestanding `|` text pipe.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_regex.h"
#include "base/base_xml.h"
#include "app/note_ui.h"
#include "app/note_commands.h"

enum {
    PLUMB_MAX_RULES = 64, PLUMB_MAX_FILE_B = 128 * 1024, PLUMB_TARGET_CAP = 256, PLUMB_LABEL_CAP = 96,
    PLUMB_EXPAND_CAP = 1024, PLUMB_TIP_MAX = 96, PLUMB_SAME_SEC_WIN = 1, PLUMB_CMD_PFX_LEN = 4,
    PLUMB_DRIVE_LEN = 3, PLUMB_CTRL_LIMIT = 0x20, PLUMB_DEL_CHAR = 0x7F, PIPE_MAX_BYTES = 4 * 1024 * 1024,
    PIPE_OUT_GROW = 2, PIPE_LINES_INIT = 64, PIPE_FMT_DEF_COLS = 80, PIPE_FMT_MIN_C = 16,
    PIPE_FMT_MAX_C = 512, PIPE_NUM_BUF_CAP = 32, PIPE_WC_BUF_CAP = 96, PIPE_ERR_CAP = 128,
};
static const f64 PLUMB_POLL_SEC = 0.5;
typedef u8 NotePlumbAct;
enum { PLUMB_ACT_NONE = 0, PLUMB_ACT_OPEN_URL = 1, PLUMB_ACT_OPEN_FILE = 2, PLUMB_ACT_OPEN_HELP = 3, PLUMB_ACT_CMD = 4 };
typedef struct { BaseRegex re; b32 has_re; NotePlumbAct action; char target[PLUMB_TARGET_CAP], label[PLUMB_LABEL_CAP]; } NotePlumbRule;
typedef void (*NoteIniParseFn)(void *ctx, Str data);
typedef void (*NoteIniClearFn)(void *ctx);
typedef struct { i64 mtime_sec, size; u64 content_hash; b32 loaded, checked_once; f64 last_poll_sec; } NoteIniWatch;

static b32 note_path_is_abs(Str s) {
    return (s.len > 0 && (s.data[0] == '/' || s.data[0] == '\\' ||
            (s.len >= PLUMB_DRIVE_LEN && ascii_is_alpha(s.data[0]) && s.data[1] == ':'))) ? 1 : 0;
}
static void note_ini_watch_poll(NoteApp *app, NoteIniWatch *w, const char *filename,
                                isize max_bytes, f64 poll_sec, i64 same_sec_win,
                                void *ctx, NoteIniParseFn parse_fn, NoteIniClearFn clear_fn) {
    if (!app || !w || !filename || app->no_config || !app->config_dir[0]) return;
    f64 now = app->last_time_sec;
    if (w->checked_once && now > 0.0 && w->last_poll_sec > 0.0 &&
        now >= w->last_poll_sec && (now - w->last_poll_sec) < poll_sec) return;
    w->checked_once = 1;
    w->last_poll_sec = now;
    ArenaTemp scr = scratch_begin(0, 0);
    char *path = arena_push_raw(scr.arena, char, PATH_CAP);
    isize plen = cstr_fmt(path, PATH_CAP, "%s%s%s", app->config_dir,
                          cstr_find_last_char(app->config_dir, '\\') ? "\\" : "/", filename);
    i64 fsz = 0, mt = 0;
    b32 is_dir = 0;
    if (plen <= 0 || plen >= PATH_CAP || !os_fs_stat(path, &fsz, &mt, &is_dir) || is_dir) {
        if (w->loaded) {
            if (clear_fn) clear_fn(ctx);
            w->loaded = 0;
            w->mtime_sec = w->size = 0;
            w->content_hash = 0;
        }
    } else if (!w->loaded || mt != w->mtime_sec || fsz != w->size || os_unix_time_sec() <= mt + same_sec_win) {
        u8 *data = 0;
        isize len = 0;
        if (os_fs_read_file(path, max_bytes, &data, &len)) {
            u64 h = (data && len > 0) ? hash64_bytes(data, len) : 0u;
            w->mtime_sec = mt;
            w->size = fsz;
            if (!w->loaded || h != w->content_hash) {
                w->content_hash = h;
                w->loaded = 1;
                if (parse_fn) parse_fn(ctx, str_make(data, len));
            }
        }
        os_mem_free(data);
    }
    scratch_end(scr);
}

typedef struct { NotePlumbRule rules[PLUMB_MAX_RULES]; i32 rule_count; NoteIniWatch watch; } NotePlumber;

static void npl_clear_rules(NotePlumber *pl) {
    if (!pl) return;
    for (i32 i = 0; i < pl->rule_count; ++i) {
        if (pl->rules[i].has_re) base_regex_free(&pl->rules[i].re);
    }
    mem_zero(pl->rules, sizeof(pl->rules));
    pl->rule_count = 0;
}
void note_plumber_free(NoteApp *app) {
    if (!app || !app->plumber) return;
    npl_clear_rules((NotePlumber *)app->plumber);
    os_mem_free(app->plumber);
    app->plumber = 0;
}
static void npl_commit_rule(NotePlumber *pl, Str pat, b32 ci, NotePlumbAct act, Str tgt, Str lbl) {
    if (!pl || pl->rule_count >= PLUMB_MAX_RULES || pat.len <= 0 || act == PLUMB_ACT_NONE || tgt.len <= 0) return;
    NotePlumbRule *r = &pl->rules[pl->rule_count];
    mem_zero(r, sizeof(*r));
    if (!base_regex_compile(&r->re, pat, ci, 0, 0)) return;
    r->has_re = 1;
    r->action = act;
    cstr_copy(r->target, PLUMB_TARGET_CAP, tgt);
    cstr_copy(r->label, PLUMB_LABEL_CAP, lbl);
    pl->rule_count++;
}
static void note_plumber_parse_ini(NotePlumber *pl, Str ini) {
    if (!pl) return;
    npl_clear_rules(pl);
    b32 in_rule = 0, ci = 0;
    NotePlumbAct act = PLUMB_ACT_NONE;
    Str pat = STR_EMPTY, tgt = STR_EMPTY, lbl = STR_EMPTY;
    for (Str rem = ini; rem.len > 0;) {
        Cut lc = str_cut(rem, '\n');
        Str line = str_trim(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        if (line.len == 0 || line.data[0] == '#' || line.data[0] == ';') continue;
        if (line.data[0] == '[' && line.data[line.len - 1] == ']') {
            if (in_rule) npl_commit_rule(pl, pat, ci, act, tgt, lbl);
            Str sec = str_trim(str_slice(line, 1, line.len - 1));
            in_rule = (str_eq_nocase(sec, STR("rule")) || (str_starts_with_nocase(sec, STR("rule")) && sec.len > PLUMB_CMD_PFX_LEN &&
                       (sec.data[PLUMB_CMD_PFX_LEN] == ' ' || sec.data[PLUMB_CMD_PFX_LEN] == ':' || sec.data[PLUMB_CMD_PFX_LEN] == '_' || sec.data[PLUMB_CMD_PFX_LEN] == '.'))) ? 1 : 0;
            ci = 0;
            act = PLUMB_ACT_NONE;
            pat = tgt = lbl = STR_EMPTY;
            continue;
        }
        Cut kv = in_rule ? str_cut(line, '=') : (Cut){0};
        if (!kv.ok) continue;
        Str k = str_trim(kv.head), v = str_trim(kv.tail);
        if (str_eq_nocase(k, STR("match"))) pat = v;
        else if (str_eq_nocase(k, STR("target"))) tgt = v;
        else if (str_eq_nocase(k, STR("label"))) lbl = v;
        else if (str_eq_nocase(k, STR("case_insensitive"))) ci = (str_eq(v, STR("1")) || str_eq_nocase(v, STR("true"))) ? 1 : 0;
        else if (str_eq_nocase(k, STR("action"))) act = str_eq_nocase(v, STR("open_url")) ? PLUMB_ACT_OPEN_URL
            : str_eq_nocase(v, STR("open_file")) ? PLUMB_ACT_OPEN_FILE : str_eq_nocase(v, STR("open_help")) ? PLUMB_ACT_OPEN_HELP
            : str_eq_nocase(v, STR("cmd")) ? PLUMB_ACT_CMD : PLUMB_ACT_NONE;
    }
    if (in_rule) npl_commit_rule(pl, pat, ci, act, tgt, lbl);
}
static void npl_clear_cb(void *ctx) { npl_clear_rules((NotePlumber *)ctx); }
static void npl_parse_cb(void *ctx, Str data) { note_plumber_parse_ini((NotePlumber *)ctx, data); }
static void npl_poll_reload(NoteApp *app, NotePlumber *pl) {
    if (!pl) return;
    note_ini_watch_poll(app, &pl->watch, "plumbing.ini", PLUMB_MAX_FILE_B, PLUMB_POLL_SEC,
                        PLUMB_SAME_SEC_WIN, pl, npl_parse_cb, npl_clear_cb);
}

static b32 npl_is_safe_url(Str s) {
    if (!s.data || s.len <= 0 || s.len >= URL_CAP) return 0;
    for (isize i = 0; i < s.len; ++i) {
        if (s.data[i] <= (u8)PLUMB_CTRL_LIMIT || s.data[i] == (u8)PLUMB_DEL_CHAR) return 0;
    }
    if (str_starts_with_nocase(s, STR("javascript:")) || str_starts_with_nocase(s, STR("vbscript:")) ||
        str_starts_with_nocase(s, STR("data:")) || str_starts_with_nocase(s, STR("blob:"))) return 0;
    return (str_starts_with_nocase(s, STR("https://")) || str_starts_with_nocase(s, STR("http://")) ||
            str_starts_with_nocase(s, STR("mailto:")) || str_find(s, STR("://")) > 0) ? 1 : 0;
}
static b32 npl_exec_file(NoteApp *app, NoteTab *tab, Str expanded, Arena *scr) {
    Str base = expanded;
    i64 ln = 0;
    for (isize i = expanded.len - 1; i > 0 && expanded.data[i] != '/' && expanded.data[i] != '\\'; --i) {
        if (expanded.data[i] == ':') {
            if (!(i == 1 && ascii_is_alpha(expanded.data[0])) && str_parse_i64(str_slice(expanded, i + 1, expanded.len), &ln) && ln > 0) {
                base = str_slice(expanded, 0, i);
            }
            break;
        }
    }
    b32 is_abs = note_path_is_abs(base);
    char *res = arena_push_raw(scr, char, PATH_CAP);
    if (!is_abs && tab && !tab->is_scratch && tab->path[0]) {
        Str tp = str_from_cstr(tab->path);
        isize sep = IDX_NONE;
        for (isize i = tp.len - 1; i >= 0 && sep == IDX_NONE; --i) {
            if (tp.data[i] == '/' || tp.data[i] == '\\') sep = i;
        }
        if (sep > 0) cstr_fmt(res, PATH_CAP, "%.*s/%.*s", (i32)sep, tp.cdata, (i32)base.len, base.cdata);
        else cstr_copy(res, PATH_CAP, base);
    } else cstr_copy(res, PATH_CAP, base);
    b32 is_dir = 0;
    if (!os_fs_stat(res, 0, 0, &is_dir)) {
        note_app_set_status_fmt(app, "Plumber: file not found: %s", res);
        return 0;
    }
    if (is_dir) {
        os_open_folder(res);
        return 1;
    }
    i32 ti = note_app_open_path_ex(app, res, 0, 0);
    if (ti >= 0 && ln > 0 && ti < app->tab_count) {
        i64 lo = 0;
        doc_line_bounds(&app->tabs[ti].doc, i64_clamp(0, ln - 1, i64_max(0, doc_total_lines(&app->tabs[ti].doc) - 1)), &lo, 0, 0);
        doc_move_cursor(&app->tabs[ti].doc, lo, 0);
        note_app_center_cursor(app, &app->tabs[ti]);
    }
    return ti >= 0;
}
static b32 npl_exec_action(NoteApp *app, NoteTab *tab, NotePlumbAct act, Str exp) {
    if (!app || exp.len <= 0) return 0;
    ArenaTemp scr = scratch_begin(0, 0);
    b32 ok = 0;
    if (act == PLUMB_ACT_OPEN_URL) {
        if (!npl_is_safe_url(exp)) note_app_set_status(app, "Plumber: blocked unsafe URL");
        else {
            os_open_url(str_to_cstr(scr.arena, exp));
            note_app_set_status_fmt(app, "Plumber: opened %.*s", (i32)isize_min(exp.len, PLUMB_TIP_MAX), exp.cdata);
            ok = 1;
        }
    } else if (act == PLUMB_ACT_OPEN_HELP) ok = note_help_open_uri(app, exp, 0);
    else if (act == PLUMB_ACT_OPEN_FILE) ok = npl_exec_file(app, tab, exp, scr.arena);
    else if (act == PLUMB_ACT_CMD) {
        Str cmd = str_trim(exp);
        if (cmd.len > 0 && cmd.data[0] == '|') ok = note_pipe_exec(app, cmd, app->last_time_sec);
        else {
            if (str_starts_with_nocase(cmd, STR("cmd_"))) cmd = str_slice(cmd, PLUMB_CMD_PFX_LEN, cmd.len);
            u32 cid = note_cmd_id_from_name(cmd);
            if (cid != CMD_NONE) ok = note_cmd_exec(app, (NoteCmdId)cid, app->last_time_sec);
            else note_app_set_status_fmt(app, "Plumber: unknown command '%.*s'", (i32)cmd.len, cmd.cdata);
        }
    }
    scratch_end(scr);
    return ok;
}
b32 note_plumber_route(NoteApp *app, NoteTab *tab, Str clicked_text, char *out_tip, isize tip_cap, b32 execute) {
    if (!app || clicked_text.len <= 0) return 0;
    if (!app->plumber && !app->no_config && app->config_dir[0]) app->plumber = os_mem_calloc(1, sizeof(NotePlumber));
    NotePlumber *pl = (NotePlumber *)app->plumber;
    if (!pl) return 0;
    npl_poll_reload(app, pl);
    Str text = str_trim(clicked_text);
    for (i32 i = 0; i < pl->rule_count && text.len > 0; ++i) {
        const NotePlumbRule *r = &pl->rules[i];
        BaseRegexSpan caps[BASE_REGEX_MAX_CAPS];
        i32 cap_cnt = 0;
        if (!r->has_re || !base_regex_find(&r->re, text, 0, 1, 1, caps, &cap_cnt)) continue;
        ArenaTemp scr = scratch_begin(0, 0);
        char *exp = arena_push_raw(scr.arena, char, PLUMB_EXPAND_CAP);
        Str exp_s = str_trim(str_make(exp, base_regex_expand_replace(str_from_cstr(r->target), text, caps, cap_cnt, exp, PLUMB_EXPAND_CAP)));
        if (out_tip && tip_cap > 1) {
            StrBuf sb = sb_from_buf(out_tip, tip_cap);
            sb_fmt(&sb, "%.*s%s \xC2\xB7 Ctrl+Click", (i32)isize_min(exp_s.len, PLUMB_TIP_MAX), exp_s.cdata ? exp_s.cdata : "", (exp_s.len > PLUMB_TIP_MAX) ? "..." : "");
            if (r->label[0]) {
                char *lbl = arena_push_raw(scr.arena, char, PLUMB_LABEL_CAP);
                isize ll = base_regex_expand_replace(str_from_cstr(r->label), text, caps, cap_cnt, lbl, PLUMB_LABEL_CAP);
                if (ll > 0) sb_fmt(&sb, " \xC2\xB7 %.*s", (i32)ll, lbl);
            }
        }
        b32 ok = execute ? npl_exec_action(app, tab, r->action, exp_s) : 1;
        scratch_end(scr);
        return ok;
    }
    return 0;
}

/* ---- Plan 9 `|` Pipe Built-In Text Filters ---- */

static b32 pipe_ch(XmlBuf *b, char c) {
    u8 ch = (u8)c;
    return xml_buf_append_raw(b, str_make(&ch, 1));
}
static Str *pipe_split_lines(Str input, isize *out_n, b32 *out_tnl) {
    *out_n = 0;
    *out_tnl = 0;
    if (input.len <= 0) return 0;
    isize body = input.len;
    if (input.data[body - 1] == '\n') {
        *out_tnl = 1;
        body--;
        if (body > 0 && input.data[body - 1] == '\r') body--;
    } else if (input.data[body - 1] == '\r') {
        *out_tnl = 1;
        body--;
    }
    isize cap = PIPE_LINES_INIT, n = 0, st = 0;
    Str *lines = (Str *)os_mem_alloc((usize)cap * sizeof(Str));
    if (!lines) return 0;
    for (isize i = 0; i <= body; ++i) {
        b32 is_end = (i == body) ? 1 : 0;
        b32 is_eol = (!is_end && (input.data[i] == '\n' || input.data[i] == '\r')) ? 1 : 0;
        if (!is_end && !is_eol) continue;
        if (n >= cap) {
            cap *= PIPE_OUT_GROW;
            Str *nl = (Str *)os_mem_realloc(lines, (usize)cap * sizeof(Str));
            if (!nl) {
                os_mem_free(lines);
                return 0;
            }
            lines = nl;
        }
        lines[n++] = str_make(input.data + st, i - st);
        if (is_eol && input.data[i] == '\r' && i + 1 < body && input.data[i + 1] == '\n') i++;
        st = i + 1;
    }
    *out_n = n;
    return lines;
}
static i32 pipe_cmp_line(Str a, Str b, b32 ci, b32 rev) {
    isize lim = isize_min(a.len, b.len);
    i32 cmp = 0;
    for (isize i = 0; i < lim && cmp == 0; ++i) {
        u8 ca = ci ? ascii_lower(a.data[i]) : a.data[i], cb = ci ? ascii_lower(b.data[i]) : b.data[i];
        if (ca != cb) cmp = (ca < cb) ? -1 : 1;
    }
    if (cmp == 0 && a.len != b.len) cmp = (a.len < b.len) ? -1 : 1;
    return rev ? -cmp : cmp;
}
static void pipe_sort_lines(Str *lines, isize n, b32 ci, b32 rev) {
    Str *tmp = (n > 1) ? (Str *)os_mem_alloc((usize)n * sizeof(Str)) : 0;
    if (!tmp) return;
    for (isize w = 1; w < n; w *= PIPE_OUT_GROW) {
        for (isize lo = 0; lo < n; lo += w * PIPE_OUT_GROW) {
            isize mid = isize_min(lo + w, n), hi = isize_min(lo + w * PIPE_OUT_GROW, n), i = lo, j = mid, k = lo;
            while (i < mid && j < hi) tmp[k++] = (pipe_cmp_line(lines[i], lines[j], ci, rev) <= 0) ? lines[i++] : lines[j++];
            while (i < mid) tmp[k++] = lines[i++];
            while (j < hi) tmp[k++] = lines[j++];
        }
        mem_copy(lines, tmp, (usize)n * sizeof(Str));
    }
    os_mem_free(tmp);
}
static isize pipe_dedupe_adj(Str *lines, isize n, b32 ci) {
    isize keep = 0;
    for (isize i = 0; i < n; ++i) {
        if (keep == 0 || pipe_cmp_line(lines[keep - 1], lines[i], ci, 0) != 0) lines[keep++] = lines[i];
    }
    return keep;
}
static b32 pipe_join_lines(XmlBuf *out, const Str *lines, isize n, b32 tnl) {
    b32 ok = 1;
    for (isize i = 0; i < n && ok; ++i) {
        if (i > 0) ok = pipe_ch(out, '\n');
        if (ok) ok = xml_buf_append_raw(out, lines[i]);
    }
    return (ok && tnl && n > 0) ? pipe_ch(out, '\n') : ok;
}
static b32 pipe_is_shell_var_start(u8 c) {
    return (c == '(' || c == '{' || c == '_' || ascii_is_alnum(c)) ? 1 : 0;
}
static b32 pipe_has_shell_meta(Str s, b32 allow_regex_dollar) {
    u8 q = 0;
    for (isize i = 0; i < s.len; ++i) {
        u8 c = s.data[i];
        if (q == '\'') {
            if (c == '\'') q = 0;
            continue;
        }
        if (q == '"') {
            if (c == '\\' && i + 1 < s.len) {
                i++;
                continue;
            }
            if (c == '"') {
                q = 0;
                continue;
            }
            if (c == '`') return 1;
            if (c == '$' && (!allow_regex_dollar || (i + 1 < s.len && pipe_is_shell_var_start(s.data[i + 1])))) return 1;
            continue;
        }
        if (c == '\'' || c == '"') {
            q = c;
            continue;
        }
        if (c == '\\' && i + 1 < s.len) {
            i++;
            continue;
        }
        if (c == '|' || c == ';' || c == '&' || c == '>' || c == '<' || c == '`') return 1;
        if (c == '$' && (!allow_regex_dollar || (i + 1 < s.len && pipe_is_shell_var_start(s.data[i + 1])))) return 1;
    }
    return 0;
}
static Str pipe_parse_flags(Str args, b32 *out_r, b32 *out_u, b32 *out_v, b32 *out_i, b32 *out_bad) {
    if (out_bad) *out_bad = 0;
    Str rem = str_trim(args);
    while (rem.len > 1 && rem.data[0] == '-') {
        Cut c = str_cut(rem, ' ');
        for (isize k = 1; k < c.head.len; ++k) {
            if (out_r && c.head.data[k] == 'r') *out_r = 1;
            else if (out_u && c.head.data[k] == 'u') *out_u = 1;
            else if (out_v && c.head.data[k] == 'v') *out_v = 1;
            else if (out_i && c.head.data[k] == 'i') *out_i = 1;
            else {
                if (out_bad) *out_bad = 1;
                return rem;
            }
        }
        rem = c.ok ? str_trim(c.tail) : STR_EMPTY;
    }
    return rem;
}
static b32 pipe_run_fmt(XmlBuf *out, const Str *lines, isize n, i32 cols, b32 tnl) {
    b32 emitted = 0, ok = 1;
    for (isize i = 0; i < n && ok;) {
        if (str_trim(lines[i]).len == 0) {
            if (emitted) ok = pipe_ch(out, '\n');
            emitted = 1;
            i++;
            continue;
        }
        if (emitted) ok = pipe_ch(out, '\n');
        for (i32 col = 0; i < n && ok && str_trim(lines[i]).len > 0; ++i) {
            for (isize p = 0; p < lines[i].len && ok;) {
                while (p < lines[i].len && ascii_is_space(lines[i].data[p])) p++;
                isize ws = p;
                while (p < lines[i].len && !ascii_is_space(lines[i].data[p])) p++;
                if (p <= ws) break;
                Str w = str_make(lines[i].data + ws, p - ws);
                if (col > 0) {
                    ok = pipe_ch(out, (col + 1 + (i32)w.len > cols) ? '\n' : ' ');
                    col = (col + 1 + (i32)w.len > cols) ? 0 : (col + 1);
                }
                if (ok) ok = xml_buf_append_raw(out, w);
                col += (i32)w.len;
            }
        }
        emitted = 1;
    }
    return (ok && tnl && emitted) ? pipe_ch(out, '\n') : ok;
}
static b32 pipe_run_grep(XmlBuf *out, const Str *lines, isize n, Str rem, b32 inv, b32 ci,
                         b32 tnl, char *err, isize err_cap) {
    if (rem.len >= 2 && ((rem.data[0] == '"' && rem.data[rem.len - 1] == '"') ||
                         (rem.data[0] == '\'' && rem.data[rem.len - 1] == '\''))) rem = str_slice(rem, 1, rem.len - 1);
    if (rem.len <= 0) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Pipe grep: missing pattern");
        return 0;
    }
    BaseRegex re;
    if (!base_regex_compile(&re, rem, ci, err, err_cap)) return 0;
    isize kept = 0;
    b32 ok = 1;
    for (isize i = 0; i < n && ok; ++i) {
        b32 hit = base_regex_find(&re, lines[i], 0, 1, 1, 0, 0);
        if (inv ? !hit : hit) {
            if (kept++ > 0) ok = pipe_ch(out, '\n');
            if (ok) ok = xml_buf_append_raw(out, lines[i]);
        }
    }
    if (ok && tnl && kept > 0) ok = pipe_ch(out, '\n');
    base_regex_free(&re);
    return ok;
}
static b32 pipe_line_filter(Str verb, Str args, Str input, XmlBuf *out,
                            b32 *out_unknown, char *err, isize err_cap) {
    b32 is_sort = str_eq_nocase(verb, STR("sort"));
    b32 is_uniq = str_eq_nocase(verb, STR("uniq"));
    b32 is_trim = str_eq_nocase(verb, STR("trim"));
    b32 is_rev = str_eq_nocase(verb, STR("reverse"));
    b32 is_num = str_eq_nocase(verb, STR("number"));
    b32 is_grep = str_eq_nocase(verb, STR("grep"));
    b32 rev = 0, uniq = 0, ci = 0, inv = 0, bad = 0;
    i64 cols = PIPE_FMT_DEF_COLS;
    Str grep_pat = STR_EMPTY;
    if (is_trim || is_rev || is_num) {
        if (args.len > 0) {
            if (out_unknown) *out_unknown = 1;
            return 0;
        }
    } else if (is_sort) {
        Str rem = pipe_parse_flags(args, &rev, &uniq, 0, &ci, &bad);
        if (bad || rem.len > 0) {
            if (out_unknown) *out_unknown = 1;
            return 0;
        }
    } else if (is_uniq) {
        Str rem = pipe_parse_flags(args, 0, 0, 0, &ci, &bad);
        if (bad || rem.len > 0) {
            if (out_unknown) *out_unknown = 1;
            return 0;
        }
    } else if (is_grep) {
        grep_pat = pipe_parse_flags(args, 0, 0, &inv, &ci, &bad);
        if (bad) {
            if (out_unknown) *out_unknown = 1;
            return 0;
        }
    } else if (args.len > 0) {
        if (args.data[0] == '-' || args.data[0] == '+' || !str_parse_i64(args, &cols) || cols <= 0) {
            if (out_unknown) *out_unknown = 1;
            return 0;
        }
        cols = i64_clamp(PIPE_FMT_MIN_C, cols, PIPE_FMT_MAX_C);
    }
    isize n = 0;
    b32 tnl = 0, ok = 1;
    Str *lines = pipe_split_lines(input, &n, &tnl);
    if (is_sort) {
        pipe_sort_lines(lines, n, ci, rev);
        ok = pipe_join_lines(out, lines, uniq ? pipe_dedupe_adj(lines, n, ci) : n, tnl);
    } else if (is_uniq) ok = pipe_join_lines(out, lines, pipe_dedupe_adj(lines, n, ci), tnl);
    else if (is_trim) {
        for (isize i = 0; i < n; ++i) lines[i] = str_trim(lines[i]);
        ok = pipe_join_lines(out, lines, n, tnl);
    } else if (is_rev) {
        for (isize i = 0; i < n / 2; ++i) {
            Str t = lines[i];
            lines[i] = lines[n - 1 - i];
            lines[n - 1 - i] = t;
        }
        ok = pipe_join_lines(out, lines, n, tnl);
    } else if (is_num) {
        char nb[PIPE_NUM_BUF_CAP];
        for (isize i = 0; i < n && ok; ++i) {
            if (i > 0) ok = pipe_ch(out, '\n');
            if (ok) ok = xml_buf_append_raw(out, str_make(nb, cstr_fmt(nb, PIPE_NUM_BUF_CAP, "%lld. ", (i64)(i + 1))));
            if (ok) ok = xml_buf_append_raw(out, lines[i]);
        }
        if (ok && tnl && n > 0) ok = pipe_ch(out, '\n');
    } else if (is_grep) ok = pipe_run_grep(out, lines, n, grep_pat, inv, ci, tnl, err, err_cap);
    else ok = pipe_run_fmt(out, lines, n, (i32)cols, tnl);
    os_mem_free(lines);
    return ok;
}
b32 note_pipe_run_builtin(Str raw_cmd, Str input, u8 **out_buf, isize *out_len,
                          b32 *out_unknown, char *err, isize err_cap) {
    *out_buf = 0;
    *out_len = 0;
    if (out_unknown) *out_unknown = 0;
    Str cmd = str_trim(raw_cmd);
    if (cmd.len > 0 && cmd.data[0] == '|') cmd = str_trim(str_slice(cmd, 1, cmd.len));
    if (cmd.len <= 0) {
        if (err && err_cap > 0) cstr_copy_cstr(err, err_cap, "Pipe: empty command");
        return 0;
    }
    Cut sp = str_cut(cmd, ' ');
    Str verb = str_trim(sp.head), args = sp.ok ? str_trim(sp.tail) : STR_EMPTY;
    if (pipe_has_shell_meta(cmd, str_eq_nocase(verb, STR("grep")))) {
        if (out_unknown) *out_unknown = 1;
        return 0;
    }
    XmlBuf out = {0};
    b32 ok = 1;
    if (str_eq_nocase(verb, STR("upper")) || str_eq_nocase(verb, STR("lower")) || str_eq_nocase(verb, STR("title"))) {
        if (args.len > 0) {
            if (out_unknown) *out_unknown = 1;
            ok = 0;
        } else {
            b32 up = str_eq_nocase(verb, STR("upper")), lo = str_eq_nocase(verb, STR("lower")), ws = 1;
            for (isize i = 0; i < input.len && ok; ++i) {
                u8 ch = up ? ascii_upper(input.data[i]) : (lo ? ascii_lower(input.data[i]) : (ws ? ascii_upper(input.data[i]) : ascii_lower(input.data[i])));
                ws = ascii_is_alnum(input.data[i]) ? 0 : 1;
                ok = pipe_ch(&out, (char)ch);
            }
        }
    } else if (str_eq_nocase(verb, STR("wc"))) {
        if (args.len > 0) {
            if (out_unknown) *out_unknown = 1;
            ok = 0;
        } else {
            b32 ends_nl = (input.len > 0 && (input.data[input.len - 1] == '\n' || input.data[input.len - 1] == '\r')) ? 1 : 0;
            i64 lc = (input.len > 0 && !ends_nl) ? 1 : 0;
            i64 wc = 0;
            b32 in_w = 0;
            for (isize i = 0; i < input.len; ++i) {
                u8 c = input.data[i];
                if (c == '\r') {
                    lc++;
                    if (i + 1 < input.len && input.data[i + 1] == '\n') i++;
                    in_w = 0;
                    continue;
                }
                if (c == '\n') lc++;
                if (ascii_is_space(c)) in_w = 0;
                else if (!in_w) {
                    in_w = 1;
                    wc++;
                }
            }
            char wcb[PIPE_WC_BUF_CAP];
            ok = xml_buf_append_raw(&out, str_make(wcb, cstr_fmt(wcb, PIPE_WC_BUF_CAP, "%lld lines, %lld words, %lld bytes%s",
                                    lc, wc, (i64)input.len, ends_nl ? "\n" : "")));
        }
    } else if (str_eq_nocase(verb, STR("sort")) || str_eq_nocase(verb, STR("uniq")) || str_eq_nocase(verb, STR("trim")) ||
               str_eq_nocase(verb, STR("reverse")) || str_eq_nocase(verb, STR("number")) ||
               str_eq_nocase(verb, STR("grep")) || str_eq_nocase(verb, STR("fmt"))) {
        ok = pipe_line_filter(verb, args, input, &out, out_unknown, err, err_cap);
    } else {
        if (out_unknown) *out_unknown = 1;
        ok = 0;
    }
    if (!ok) {
        xml_buf_free(&out);
        return 0;
    }
    *out_buf = out.data;
    *out_len = out.len;
    return 1;
}
static u8 *pipe_norm_eol_alloc(Str src, NoteEol eol, isize *out_len) {
    if (out_len) *out_len = 0;
    if (!src.data || src.len <= 0) return 0;
    usize cap = (eol == NOTE_EOL_CRLF) ? ((usize)src.len * (usize)PIPE_OUT_GROW + (usize)PIPE_OUT_GROW)
                                       : ((usize)src.len + (usize)PIPE_OUT_GROW);
    u8 *dst = (u8 *)os_mem_alloc(cap);
    if (!dst) return 0;
    isize n = 0;
    for (isize i = 0; i < src.len; ++i) {
        u8 c = src.data[i];
        if (c == '\r' || c == '\n') {
            if (c == '\r' && i + 1 < src.len && src.data[i + 1] == '\n') i++;
            if (eol == NOTE_EOL_CRLF) {
                dst[n++] = '\r';
                dst[n++] = '\n';
            } else {
                dst[n++] = (eol == NOTE_EOL_CR) ? '\r' : '\n';
            }
        } else {
            dst[n++] = c;
        }
    }
    if (out_len) *out_len = n;
    return dst;
}
b32 note_pipe_exec(NoteApp *app, Str shell_cmd, f64 now_sec) {
    NoteTab *tab = app ? note_app_active_tab(app) : 0;
    if (!app) return 0;
    if (!tab || tab->is_diff || tab->is_virtual_doc || tab->doc.is_binary) {
        note_app_set_status(app, "Pipe unavailable for current tab");
        return 0;
    }
    i64 lo = 0, hi = 0;
    b32 has_sel = doc_sel_range(&tab->doc, &lo, &hi);
    if (!has_sel) {
        lo = 0;
        hi = tab->doc.total_bytes;
    }
    i64 span = hi - lo;
    if (span > (i64)PIPE_MAX_BYTES) {
        note_app_set_status(app, "Pipe input exceeds 4 MiB limit");
        return 0;
    }
    u8 *in_buf = (span > 0) ? (u8 *)os_mem_alloc((usize)span) : 0, *out_buf = 0;
    if (span > 0 && !in_buf) return 0;
    if (span > 0) (void)doc_read_bytes(&tab->doc, lo, in_buf, span);
    isize out_len = 0;
    b32 is_unknown = 0;
    char err[PIPE_ERR_CAP] = {0};
    b32 ok = note_pipe_run_builtin(shell_cmd, str_make(in_buf, (isize)span), &out_buf, &out_len, &is_unknown, err, PIPE_ERR_CAP);
    Arena ext_arena = {0};
    Str ext_out = STR_EMPTY;
    b32 used_ext = 0;
    if (!ok && is_unknown) {
        Str ext_cmd = str_trim(shell_cmd);
        if (ext_cmd.len > 0 && ext_cmd.data[0] == '|') ext_cmd = str_trim(str_slice(ext_cmd, 1, ext_cmd.len));
        ext_arena = arena_create(KB(PIPE_LINES_INIT));
        ok = note_tasks_external_pipe(app, ext_cmd, str_make(in_buf, (isize)span), &ext_arena, &ext_out, err, PIPE_ERR_CAP);
        used_ext = 1;
    }
    os_mem_free(in_buf);
    if (!ok) {
        arena_destroy(&ext_arena);
        note_app_set_status(app, err[0] ? err : "Pipe command failed");
        return 0;
    }
    Str final_out = used_ext ? ext_out : str_make(out_buf, out_len);
    b32 need_norm = 0;
    if (final_out.len > 0) {
        if (tab->doc.eol != NOTE_EOL_LF) need_norm = 1;
        else {
            for (isize i = 0; i < final_out.len; ++i) {
                if (final_out.data[i] == '\r') {
                    need_norm = 1;
                    break;
                }
            }
        }
    }
    u8 *norm_buf = 0;
    Str repl = final_out;
    b32 applied = 0;
    if (need_norm) {
        isize norm_len = 0;
        norm_buf = pipe_norm_eol_alloc(final_out, tab->doc.eol, &norm_len);
        if (norm_buf) repl = str_make(norm_buf, norm_len);
    }
    if (!need_norm || norm_buf) {
        i64 cur_after = lo + (i64)repl.len;
        i64 anc_after = (has_sel && repl.len > 0) ? lo : cur_after;
        b32 sel_after = (has_sel && repl.len > 0) ? 1 : 0;
        applied = doc_replace_range(&tab->doc, lo, hi, repl, cur_after, anc_after, sel_after, now_sec);
    }
    i64 repl_bytes = (i64)repl.len;
    os_mem_free(norm_buf);
    os_mem_free(out_buf);
    arena_destroy(&ext_arena);
    if (applied) {
        note_cmd_mark_tab_edited(app, tab, now_sec);
        tab->max_scroll_valid = 0;
        app->fast_paint.valid = 0;
        app->immediate_redraw = 1;
        Str cs = str_trim(shell_cmd);
        note_app_set_status_fmt(app, "Pipe '%.*s' applied (%lld -> %lld bytes)", (i32)isize_min(cs.len, PIPE_NUM_BUF_CAP), cs.cdata, span, repl_bytes);
    }
    return applied;
}
