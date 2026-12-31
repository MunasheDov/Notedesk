#pragma once

/*
 * app/note_agent.h — Agent Control Protocol & Headless/IPC Command Executor (Pure C11).
 *
 * Semicolon/newline-separated, END-delimited command stream with quote-aware escaping
 * and lossless DATA_BEGIN <bytes> / DATA_END read-out framing.
 * Zero libc/POSIX, Win64 -Wstack-usage=4096 safe, all static so test_core.c can include directly.
 */

#include "app/note_commands.h"

enum {
    NOTE_AGENT_MAX_ARGS       = 16,
    NOTE_AGENT_READ_MAX       = 4 * 1024 * 1024,
    NOTE_AGENT_READ_BYTES_MAX = 1024 * 1024,
    NOTE_AGENT_OUT_CAP        = 4 * 1024 * 1024 + 256 * 1024,
    NOTE_AGENT_FRAME_RESERVE  = 128,
    NOTE_AGENT_FIND_DEF_MAX   = 200,
    NOTE_AGENT_FIND_ABS_MAX   = 10000,
    NOTE_AGENT_STDIO_CHUNK    = 16384,
    NOTE_AGENT_STDIO_INIT     = 65536,
    NOTE_AGENT_STDIO_MAX      = 16 * 1024 * 1024,
    NOTE_AGENT_IPC_REQ_CAP    = 65536,
    NOTE_AGENT_CMD_JOIN_CAP   = 256,
    NOTE_AGENT_ARG_THREE      = 3,
    NOTE_AGENT_ARG_FOUR       = 4,
    NOTE_AGENT_ARG_FIVE       = 5,
    NOTE_AGENT_UNHANDLED      = -1,
    NOTE_AGENT_MS_PER_SEC     = 1000,
    NOTE_AGENT_TYPING_MS      = 1500,
};

typedef struct AgentPatchBuf AgentPatchBuf;
typedef struct {
    NoteApp       *app;
    Arena         *a;
    Str           *argv;
    i32            argc;
    f64            now;
    StrBuf        *out;
    const u32     *live_px;
    i32            live_w;
    i32            live_h;
    AgentPatchBuf *patch;
    i32            target_tab;
    b32            tab_scoped;
} AgentCtx;
typedef struct {
    const char *name;
    u32         val;
} AgentEnumMap;

static i64 agent_idle_ms(const NoteApp *app, f64 now) {
    f64 base = (app->last_user_input_sec > 0.0) ? app->last_user_input_sec : app->app_start_sec;
    if (base <= 0.0 || now <= base) return 0;
    return (i64)((now - base) * (f64)NOTE_AGENT_MS_PER_SEC);
}
static i64 agent_edit_idle_ms(const NoteApp *app, f64 now) {
    if (app->last_user_edit_sec <= 0.0) return IDX_NONE;
    if (now <= app->last_user_edit_sec) return 0;
    return (i64)((now - app->last_user_edit_sec) * (f64)NOTE_AGENT_MS_PER_SEC);
}
static b32 agent_is(Str s, const char *lit) { return str_eq_nocase(s, str_from_cstr(lit)); }
static i32 agent_err(StrBuf *out, const char *cmd, const char *msg) {
    sb_fmt(out, "ERR %s %s\n", cmd, msg);
    return 0;
}

static void agent_sb_qkv(StrBuf *sb, const char *prefix, const char *cstr) {
    sb_cstr(sb, prefix);
    sb_char(sb, '"');
    for (const char *p = cstr ? cstr : ""; *p; ++p) {
        char c = *p;
        if (c == '\\' || c == '"' || c == '\n' || c == '\r' || c == '\t') {
            sb_char(sb, '\\');
            sb_char(sb, (c == '\n') ? 'n' : (c == '\r') ? 'r' : (c == '\t') ? 't' : c);
        } else sb_char(sb, c);
    }
    sb_char(sb, '"');
}
static i64 agent_emit_data(StrBuf *out, const NoteDoc *doc, i64 off, i64 len) {
    off = i64_clamp(0, off, doc->total_bytes);
    i64 avail = (out->cap > out->len + NOTE_AGENT_FRAME_RESERVE)
                    ? (i64)(out->cap - out->len - NOTE_AGENT_FRAME_RESERVE) : 0;
    i64 n = i64_clamp(0, len, i64_min(doc->total_bytes - off, avail));
    sb_fmt(out, "DATA_BEGIN %lld\n", (i64)n);
    i64 got = (n > 0 && out->buf && out->len + n < out->cap)
                  ? doc_read_bytes(doc, off, out->buf + out->len, n) : 0;
    if (got > 0) {
        out->len += (isize)got;
        out->buf[out->len] = 0;
    }
    sb_cstr(out, "\nDATA_END\n");
    return got;
}
static void agent_mark_edited(NoteApp *app, NoteTab *tab, f64 now_sec) {
    if (tab->is_scratch && tab->scratch_dirty_since <= 0.0) tab->scratch_dirty_since = now_sec;
    note_app_refresh_tab_meta(app, tab);
    if (tab == note_app_active_tab(app)) note_app_sync_window_title(app);
    app->fast_paint.valid = 0;
}
static void agent_set_sel(NoteApp *app, NoteTab *tab, i64 lo, i64 hi) {
    tab->doc.sel_anchor = lo;
    tab->doc.cursor = hi;
    tab->doc.has_sel = (lo != hi) ? 1 : 0;
    app->fast_paint.valid = 0;
}

static b32 agent_parse_lit(Str s, isize pos, isize *out_off, isize *out_len, b32 *out_trunc) {
    if (out_off) *out_off = 0;
    if (out_len) *out_len = 0;
    if (out_trunc) *out_trunc = 0;
    if (!s.data || pos < 0 || pos >= s.len || s.data[pos] != '@') return 0;
    isize dp = pos + 1;
    i64 lit_n = 0;
    while (dp < s.len && ascii_is_digit(s.data[dp])) {
        lit_n = lit_n * (i64)OS_IPC_DEC_BASE + (i64)(s.data[dp] - '0');
        if (lit_n > (i64)NOTE_AGENT_STDIO_MAX) return 0;
        dp++;
    }
    if (dp == pos + 1) return 0;
    if (dp == s.len || (dp + 1 == s.len && s.data[dp] == '\r')) {
        if (out_trunc) *out_trunc = 1;
        return 1;
    }
    isize doff = IDX_NONE;
    if (s.data[dp] == '\n') doff = dp + 1;
    else if (s.data[dp] == '\r' && dp + 1 < s.len && s.data[dp + 1] == '\n') doff = dp + 2;
    else return 0;
    if ((i64)doff + lit_n > (i64)s.len) {
        if (out_trunc) *out_trunc = 1;
        return 1;
    }
    if (out_off) *out_off = doff;
    if (out_len) *out_len = (isize)lit_n;
    return 1;
}

static b32 agent_next_cmd_slice(Str stream, isize *io_pos, Str *out_cmd, b32 *out_in_q) {
    isize pos = *io_pos;
    if (out_in_q) *out_in_q = 0;
    while (pos < stream.len) {
        while (pos < stream.len && (stream.data[pos] == ';' || ascii_is_space(stream.data[pos]))) pos++;
        if (pos >= stream.len) break;
        isize start = pos;
        isize min_end = start;
        i32 qmode = OS_IPC_Q_NONE;
        b32 at_tok = 1;
        b32 trunc = 0;
        while (pos < stream.len) {
            u8 ch = stream.data[pos];
            if (qmode == OS_IPC_Q_DBL) {
                if (ch == '\\' && pos + 1 < stream.len) {
                    pos += 2;
                    continue;
                }
                if (ch == '"') qmode = OS_IPC_Q_NONE;
                pos++;
                continue;
            }
            if (qmode == OS_IPC_Q_SINGLE) {
                if (ch == '\'') {
                    if (pos + 1 < stream.len && stream.data[pos + 1] == '\'') {
                        pos += 2;
                        continue;
                    }
                    qmode = OS_IPC_Q_NONE;
                }
                pos++;
                continue;
            }
            if (qmode == OS_IPC_Q_RAW) {
                if (ch == '"') qmode = OS_IPC_Q_NONE;
                pos++;
                continue;
            }
            if (at_tok && (ch == 'r' || ch == 'R') && pos + 1 < stream.len && stream.data[pos + 1] == '"') {
                qmode = OS_IPC_Q_RAW;
                at_tok = 0;
                pos += 2;
                continue;
            }
            if ((at_tok || (pos > start && stream.data[pos - 1] == '=')) && ch == '\'') {
                qmode = OS_IPC_Q_SINGLE;
                at_tok = 0;
                pos++;
                continue;
            }
            if (ch == '"') {
                qmode = OS_IPC_Q_DBL;
                at_tok = 0;
                pos++;
                continue;
            }
            if (ch == ';' || ch == '\n' || ch == '\r') break;
            if (at_tok && ch == '@') {
                isize doff = 0;
                isize dlen = 0;
                if (agent_parse_lit(stream, pos, &doff, &dlen, &trunc)) {
                    if (trunc) {
                        pos = stream.len;
                        break;
                    }
                    pos = doff + dlen;
                    min_end = pos;
                    at_tok = 0;
                    continue;
                }
            }
            at_tok = ascii_is_space(ch);
            pos++;
        }
        isize end = pos;
        while (end > min_end && ascii_is_space(stream.data[end - 1])) end--;
        Str slice = str_make(stream.data + start, end - start);
        if (pos < stream.len && (stream.data[pos] == ';' || stream.data[pos] == '\n' || stream.data[pos] == '\r')) pos++;
        *io_pos = pos;
        if (out_in_q) *out_in_q = (qmode != OS_IPC_Q_NONE || trunc) ? 1 : 0;
        if (slice.len <= 0) continue;
        *out_cmd = slice;
        return 1;
    }
    *io_pos = pos;
    *out_cmd = STR_EMPTY;
    return 0;
}
static b32 agent_tokenize_cmd(Arena *a, Str cmd, Str *out_args, i32 max_args, i32 *out_argc) {
    i32 argc = 0;
    isize pos = 0;
    while (pos < cmd.len && argc < max_args) {
        while (pos < cmd.len && ascii_is_space(cmd.data[pos])) pos++;
        if (pos >= cmd.len) break;
        if (cmd.data[pos] == '"') {
            pos++;
            u8 *dst = arena_push_raw(a, u8, (cmd.len - pos) + 1);
            isize dlen = 0;
            b32 closed = 0;
            while (pos < cmd.len) {
                u8 ch = cmd.data[pos++];
                if (ch == '"') {
                    closed = 1;
                    break;
                }
                if (ch == '\\' && pos < cmd.len) {
                    u8 e = cmd.data[pos++];
                    ch = (e == 'n') ? '\n' : (e == 'r') ? '\r' : (e == 't') ? '\t' : e;
                }
                dst[dlen++] = ch;
            }
            if (!closed) return 0;
            dst[dlen] = 0;
            out_args[argc++] = str_make(dst, dlen);
        } else if (cmd.data[pos] == '\'') {
            pos++;
            u8 *dst = arena_push_raw(a, u8, (cmd.len - pos) + 1);
            isize dlen = 0;
            b32 closed = 0;
            while (pos < cmd.len) {
                u8 ch = cmd.data[pos++];
                if (ch == '\'') {
                    if (pos < cmd.len && cmd.data[pos] == '\'') {
                        dst[dlen++] = '\'';
                        pos++;
                        continue;
                    }
                    closed = 1;
                    break;
                }
                dst[dlen++] = ch;
            }
            if (!closed) return 0;
            dst[dlen] = 0;
            out_args[argc++] = str_make(dst, dlen);
        } else if ((cmd.data[pos] == 'r' || cmd.data[pos] == 'R') &&
                   pos + 1 < cmd.len && cmd.data[pos + 1] == '"') {
            pos += 2;
            isize start = pos;
            while (pos < cmd.len && cmd.data[pos] != '"') pos++;
            if (pos >= cmd.len) return 0;
            out_args[argc++] = str_make(cmd.data + start, pos - start);
            pos++;
        } else if (cmd.data[pos] == '@') {
            isize doff = 0;
            isize dlen = 0;
            b32 trunc = 0;
            if (agent_parse_lit(cmd, pos, &doff, &dlen, &trunc)) {
                if (trunc) return 0;
                out_args[argc++] = str_make(cmd.data + doff, dlen);
                pos = doff + dlen;
            } else {
                isize start = pos;
                while (pos < cmd.len && !ascii_is_space(cmd.data[pos])) pos++;
                out_args[argc++] = str_make(cmd.data + start, pos - start);
            }
        } else {
            isize start = pos;
            while (pos < cmd.len && !ascii_is_space(cmd.data[pos]) &&
                   !(cmd.data[pos] == '=' && pos + 1 < cmd.len &&
                     (cmd.data[pos + 1] == '"' || cmd.data[pos + 1] == '\''))) {
                pos++;
            }
            if (pos < cmd.len && cmd.data[pos] == '=' && pos + 1 < cmd.len &&
                (cmd.data[pos + 1] == '"' || cmd.data[pos + 1] == '\'')) {
                u8 q = cmd.data[pos + 1];
                isize klen = (pos - start) + 1;
                pos += 2;
                u8 *dst = arena_push_raw(a, u8, klen + (cmd.len - pos) + 1);
                mem_copy(dst, cmd.data + start, (usize)klen);
                isize dlen = klen;
                b32 closed = 0;
                while (pos < cmd.len) {
                    u8 ch = cmd.data[pos++];
                    if (ch == q) {
                        if (q == '\'' && pos < cmd.len && cmd.data[pos] == '\'') {
                            dst[dlen++] = '\'';
                            pos++;
                            continue;
                        }
                        closed = 1;
                        break;
                    }
                    if (q == '"' && ch == '\\' && pos < cmd.len) {
                        u8 e = cmd.data[pos++];
                        ch = (e == 'n') ? '\n' : (e == 'r') ? '\r' : (e == 't') ? '\t' : e;
                    }
                    dst[dlen++] = ch;
                }
                if (!closed) return 0;
                dst[dlen] = 0;
                out_args[argc++] = str_make(dst, dlen);
            } else {
                out_args[argc++] = str_make(cmd.data + start, pos - start);
            }
        }
    }
    *out_argc = argc;
    return 1;
}
static b32 agent_find_batch_end(const u8 *buf, isize len, b32 at_eof, isize *out_blen, isize *out_con) {
    isize pos = 0;
    Str slice = STR_EMPTY;
    b32 in_q = 0;
    b32 any = 0;
    while (agent_next_cmd_slice(str_make(buf, len), &pos, &slice, &in_q)) {
        if (!in_q && agent_is(slice, "END")) {
            isize con = pos;
            while (con < len && (buf[con] == ' ' || buf[con] == '\t')) con++;
            if (con < len && buf[con] == '\r') con++;
            if (con < len && buf[con] == '\n') con++;
            *out_blen = pos;
            *out_con = con;
            return 1;
        }
        any = 1;
    }
    if (!at_eof || !any) return 0;
    *out_blen = len;
    *out_con = len;
    return 1;
}
static b32 agent_parse_bool(Str s, b32 *out) {
    s = str_trim(s);
    b32 t = agent_is(s, "1") || agent_is(s, "true") || agent_is(s, "on") || agent_is(s, "yes");
    b32 f = agent_is(s, "0") || agent_is(s, "false") || agent_is(s, "off") || agent_is(s, "no");
    if (!t && !f) return 0;
    *out = t ? 1 : 0;
    return 1;
}
static b32 agent_parse_enum(Str s, const AgentEnumMap *map, isize n, u32 max_v, u32 *out) {
    i64 iv = 0;
    if (str_parse_i64(s, &iv) && iv >= 0 && iv < (i64)max_v) {
        *out = (u32)iv;
        return 1;
    }
    for (isize i = 0; i < n; ++i) {
        if (agent_is(s, map[i].name)) {
            *out = map[i].val;
            return 1;
        }
    }
    return 0;
}
static void agent_parse_find_opts(const AgentCtx *c, i32 start, b32 *cs, b32 *prev, i64 *max_m) {
    for (i32 i = start; i < c->argc; ++i) {
        Cut kv = str_cut(c->argv[i], '=');
        b32 bv = 0;
        i64 iv = 0;
        if (!kv.ok) continue;
        if (cs && agent_is(kv.head, "case") && agent_parse_bool(kv.tail, &bv)) *cs = bv;
        else if (prev && agent_is(kv.head, "prev") && agent_parse_bool(kv.tail, &bv)) *prev = bv;
        else if (max_m && agent_is(kv.head, "max") && str_parse_i64(kv.tail, &iv)) *max_m = i64_clamp(1, iv, (i64)NOTE_AGENT_FIND_ABS_MAX);
    }
}
static b32 agent_parse_lang(Str s, SynLang *out, b32 *out_auto) {
    *out_auto = agent_is(s, "auto");
    if (*out_auto || agent_is(s, "plain") || agent_is(s, "text") || agent_is(s, "plain text")) {
        *out = SYN_LANG_PLAIN;
        return 1;
    }
    SynLang by_tag = syn_lang_from_tag(s);
    if (by_tag != SYN_LANG_PLAIN) {
        *out = by_tag;
        return 1;
    }
    for (SynLang l = 0; l < SYN_LANG_COUNT; ++l) {
        if (str_eq_nocase(s, syn_lang_label(l))) {
            *out = l;
            return 1;
        }
    }
    return 0;
}
static NoteCmdId agent_find_cmd_id(Str query) {
    isize n = 0;
    const NoteCmdDef *tbl = note_commands_table(&n);
    i64 num = 0;
    if (str_parse_i64(query, &num) && num > (i64)CMD_NONE && num < (i64)CMD_COUNT) return (NoteCmdId)num;
    for (isize i = 0; i < n; ++i) if (str_eq_nocase(query, str_from_cstr(tbl[i].label))) return tbl[i].id;
    for (isize i = 0; i < n; ++i) if (str_contains_nocase(str_from_cstr(tbl[i].label), query)) return tbl[i].id;
    return CMD_NONE;
}

/* ---- Command Dispatchers (1 = OK, 0 = ERR, -1 = Unhandled) ---- */

static i32 agent_cmd_files(AgentCtx *c, NoteTab *tab) {
    Str cmd = c->argv[0];
    if (agent_is(cmd, "OPEN") || agent_is(cmd, "OPEN_NEW") || agent_is(cmd, "NEW") ||
        agent_is(cmd, "PUT_OPEN") || agent_is(cmd, "PUT_OPEN_NEW")) {
        b32 is_new = agent_is(cmd, "NEW");
        b32 replace_cur = agent_is(cmd, "OPEN") || agent_is(cmd, "PUT_OPEN");
        const char *tag = is_new ? "NEW"
                          : (agent_is(cmd, "PUT_OPEN") ? "PUT_OPEN"
                          : (agent_is(cmd, "PUT_OPEN_NEW") ? "PUT_OPEN_NEW"
                          : (agent_is(cmd, "OPEN") ? "OPEN" : "OPEN_NEW")));
        if (!is_new && (c->argc < 2 || c->argv[1].len <= 0)) return agent_err(c->out, tag, "missing path");
        i32 idx = is_new ? note_app_new_scratch_tab(c->app, 1)
                         : note_app_open_path_ex(c->app, str_to_cstr(c->a, c->argv[1]), 0, replace_cur);
        if (idx < 0) return agent_err(c->out, tag, is_new ? "max tabs reached" : "failed to open path");
        c->app->fast_paint.valid = 0;
        sb_fmt(c->out, "OK %s tab=%d\n", tag, idx);
        return 1;
    }
    if (agent_is(cmd, "SAVE") || agent_is(cmd, "SAVE_AS")) {
        b32 as = agent_is(cmd, "SAVE_AS");
        const char *tag = as ? "SAVE_AS" : "SAVE";
        if (!tab) return agent_err(c->out, tag, "no active tab");
        if (as && (c->argc < 2 || c->argv[1].len <= 0)) return agent_err(c->out, tag, "missing path");
        if (!as && !tab->is_scratch && !tab->path[0]) return agent_err(c->out, tag, "no file path; use SAVE_AS");
        b32 ok = as ? note_app_finish_save_as(c->app, c->target_tab, str_to_cstr(c->a, c->argv[1]))
                    : note_app_save_tab(c->app, c->target_tab, 0);
        if (!ok) return agent_err(c->out, tag, "failed");
        sb_fmt(c->out, "OK %s\n", tag);
        return 1;
    }
    if (agent_is(cmd, "CLOSE") || agent_is(cmd, "TAB") || agent_is(cmd, "PUT_TAB")) {
        b32 cl = agent_is(cmd, "CLOSE");
        b32 put_t = agent_is(cmd, "PUT_TAB");
        const char *tag = cl ? "CLOSE" : (put_t ? "PUT_TAB" : "TAB");
        i64 idx = (i64)(c->tab_scoped ? c->target_tab : c->app->active_tab);
        if ((!cl && c->argc < 2) || (c->argc >= 2 && !str_parse_i64(c->argv[1], &idx)) ||
            idx < 0 || idx >= (i64)c->app->tab_count) {
            return agent_err(c->out, tag, "invalid tab index");
        }
        if (cl) note_app_close_tab(c->app, (i32)idx, 1);
        else {
            c->app->active_tab = (i32)idx;
            note_app_apply_file_prefs(c->app, &c->app->tabs[c->app->active_tab]);
            note_app_sync_window_title(c->app);
        }
        c->app->fast_paint.valid = 0;
        sb_fmt(c->out, cl ? "OK CLOSE tab=%d\n" : (put_t ? "OK PUT_TAB tab=%d\n" : "OK TAB %d\n"), (i32)idx);
        return 1;
    }
    if (agent_is(cmd, "TABS") || agent_is(cmd, "GET_TABS")) {
        const char *tag = agent_is(cmd, "GET_TABS") ? "GET_TABS" : "TABS";
        for (i32 i = 0; i < c->app->tab_count; ++i) {
            const NoteTab *t = &c->app->tabs[i];
            Str lbl = syn_lang_label(t->lang);
            sb_fmt(c->out,
                   "TAB %d active=%d scratch=%d dirty=%d gen=%llu lines=%lld bytes=%lld cursor=%lld"
                   " lang=%.*s lang_manual=%d wysiwyg=%d top_line=%lld",
                   i, (i == c->app->active_tab) ? 1 : 0, t->is_scratch ? 1 : 0, t->doc.dirty ? 1 : 0,
                   (u64)t->doc.edit_gen, (i64)doc_total_lines(&t->doc), (i64)t->doc.total_bytes,
                   (i64)t->doc.cursor, (i32)lbl.len, lbl.cdata, t->lang_manual ? 1 : 0,
                   t->md_wysiwyg ? 1 : 0, (i64)t->top_line);
            agent_sb_qkv(c->out, " title=", t->display_title);
            agent_sb_qkv(c->out, " path=", t->path);
            sb_char(c->out, '\n');
        }
        sb_fmt(c->out, "OK %s count=%d\n", tag, c->app->tab_count);
        return 1;
    }
    return NOTE_AGENT_UNHANDLED;
}

static i32 agent_cmd_read(AgentCtx *c, NoteTab *tab) {
    Str cmd = c->argv[0];
    if (agent_is(cmd, "READ") || agent_is(cmd, "GET_TEXT") ||
        agent_is(cmd, "READ_BYTES") || agent_is(cmd, "GET_SELECTION")) {
        b32 is_rb = agent_is(cmd, "READ_BYTES");
        b32 is_sel = agent_is(cmd, "GET_SELECTION");
        b32 is_gt = agent_is(cmd, "GET_TEXT");
        const char *tag = is_rb ? "READ_BYTES" : (is_sel ? "GET_SELECTION" : (is_gt ? "GET_TEXT" : "READ"));
        if (!tab) return agent_err(c->out, tag, "no active tab");
        i64 off = 0;
        i64 len = tab->doc.total_bytes;
        i64 cap = is_rb || is_sel ? (i64)NOTE_AGENT_READ_BYTES_MAX : (i64)NOTE_AGENT_READ_MAX;
        if (is_rb) {
            if (c->argc < NOTE_AGENT_ARG_THREE || !str_parse_i64(c->argv[1], &off) ||
                !str_parse_i64(c->argv[2], &len) || off < 0 || len < 0) {
                return agent_err(c->out, tag, "invalid arguments");
            }
        } else if (is_sel) {
            i64 lo = tab->doc.cursor;
            i64 hi = tab->doc.cursor;
            (void)doc_sel_range(&tab->doc, &lo, &hi);
            sb_fmt(c->out, "SEL %lld %lld\n", (i64)lo, (i64)hi);
            off = lo;
            len = hi - lo;
        } else if (c->argc >= 2) {
            i64 sl = 1;
            if (!str_parse_i64(c->argv[1], &sl)) return agent_err(c->out, tag, "invalid start_line");
            i64 el = sl;
            if (c->argc >= NOTE_AGENT_ARG_THREE && !str_parse_i64(c->argv[2], &el)) return agent_err(c->out, tag, "invalid end_line");
            i64 total = doc_total_lines(&tab->doc);
            sl = i64_clamp(1, sl, total);
            off = doc_offset_from_line(&tab->doc, sl - 1);
            i64 lnext = 0;
            doc_line_bounds(&tab->doc, i64_clamp(sl, el, total) - 1, 0, 0, &lnext);
            len = (lnext > off) ? (lnext - off) : 0;
        }
        i64 got = agent_emit_data(c->out, &tab->doc, off, i64_min(len, cap));
        if (is_rb) sb_fmt(c->out, "OK READ_BYTES offset=%lld bytes=%lld\n", (i64)off, (i64)got);
        else if (is_sel) sb_cstr(c->out, "OK GET_SELECTION\n");
        else if (is_gt) sb_fmt(c->out, "OK GET_TEXT bytes=%lld\n", (i64)got);
        else sb_fmt(c->out, "OK READ bytes=%lld\n", (i64)got);
        return 1;
    }
    if (agent_is(cmd, "GET_STATE")) {
        const NoteApp *app = c->app;
        i64 cur = tab ? tab->doc.cursor : 0;
        i64 slo = cur;
        i64 shi = cur;
        if (tab) (void)doc_sel_range(&tab->doc, &slo, &shi);
        Str lang = tab ? syn_lang_label(tab->lang) : STR("Plain Text");
        Str margin = note_margin_mode_label(app->wide_margin);
        sb_fmt(c->out, "active_tab=%d\ntab=%d\ntab_count=%d", app->active_tab, c->target_tab, app->tab_count);
        agent_sb_qkv(c->out, "\npath=", tab ? tab->path : "");
        agent_sb_qkv(c->out, "\ntitle=", tab ? tab->display_title : "");
        sb_fmt(c->out, "\ndirty=%d\nscratch=%d\ngen=%llu\nlines=%lld\nbytes=%lld\ncursor=%lld\nline=%lld\ncol=%lld\nsel_lo=%lld\nsel_hi=%lld\nlang=%.*s\nmd_wysiwyg=%d\ntheme=%s",
               (tab && tab->doc.dirty) ? 1 : 0, (tab && tab->is_scratch) ? 1 : 0,
               (u64)(tab ? tab->doc.edit_gen : 0),
               (i64)(tab ? doc_total_lines(&tab->doc) : 0), (i64)(tab ? tab->doc.total_bytes : 0),
               (i64)cur, (i64)(tab ? doc_line_from_offset(&tab->doc, cur) + 1 : 0),
               (i64)(tab ? doc_col_from_offset(&tab->doc, cur) + 1 : 0), (i64)slo, (i64)shi,
               (i32)lang.len, lang.cdata, (tab && tab->md_wysiwyg) ? 1 : 0, note_app_theme(app)->id);
        agent_sb_qkv(c->out, "\neditor_font=", app->editor_font);
        agent_sb_qkv(c->out, "\ncode_font=", app->code_font);
        sb_fmt(c->out, "\nfont_size=%d\nword_wrap=%d\nline_numbers=%d\nwhitespace=%d\nwide_margin=%.*s\nrestore_session=%d\nagent_ipc=%d\ndistraction_free=%d\nidle_ms=%lld",
               app->editor_font_size, app->word_wrap ? 1 : 0, app->show_line_numbers ? 1 : 0,
               app->show_whitespace ? 1 : 0, (i32)margin.len, margin.cdata,
               app->restore_session ? 1 : 0, app->agent_ipc_enabled ? 1 : 0,
               app->distraction_free ? 1 : 0, (i64)agent_idle_ms(app, c->now));
        agent_sb_qkv(c->out, "\nstatus=", app->status_msg);
        sb_cstr(c->out, "\nOK GET_STATE\n");
        return 1;
    }
    if (agent_is(cmd, "RECENT")) {
        for (i32 i = 0; i < c->app->recent_count; ++i) {
            const NoteRecentItem *it = &c->app->recent[i];
            sb_fmt(c->out, "RECENT %d scratch=%d mtime=%lld", i, it->is_scratch ? 1 : 0, (i64)it->mtime_sec);
            agent_sb_qkv(c->out, " label=", it->label);
            agent_sb_qkv(c->out, " path=", it->path);
            sb_char(c->out, '\n');
        }
        sb_fmt(c->out, "OK RECENT count=%d\n", c->app->recent_count);
        return 1;
    }
    if (agent_is(cmd, "FIND_ALL")) {
        if (!tab || c->argc < 2 || c->argv[1].len <= 0) return agent_err(c->out, "FIND_ALL", "missing query");
        b32 cs = 0;
        i64 max_m = NOTE_AGENT_FIND_DEF_MAX;
        agent_parse_find_opts(c, 2, &cs, 0, &max_m);
        i64 pos = 0;
        i32 cnt = 0;
        i64 lo = 0;
        i64 hi = 0;
        while ((i64)cnt < max_m && pos <= tab->doc.total_bytes &&
               doc_find_next(&tab->doc, c->argv[1], pos, cs, 0, &lo, &hi) && lo >= pos) {
            sb_fmt(c->out, "MATCH %d line=%lld col=%lld lo=%lld hi=%lld\n", cnt++,
                   (i64)(doc_line_from_offset(&tab->doc, lo) + 1),
                   (i64)(doc_col_from_offset(&tab->doc, lo) + 1), (i64)lo, (i64)hi);
            pos = (hi > lo) ? hi : (lo + 1);
        }
        sb_fmt(c->out, "OK FIND_ALL count=%d\n", cnt);
        return 1;
    }
    if (agent_is(cmd, "LIST_COMMANDS")) {
        isize n = 0;
        const NoteCmdDef *tbl = note_commands_table(&n);
        for (isize i = 0; i < n; ++i) {
            sb_fmt(c->out, "CMD %u", (u32)tbl[i].id);
            agent_sb_qkv(c->out, " cat=", tbl[i].category);
            agent_sb_qkv(c->out, " label=", tbl[i].label);
            agent_sb_qkv(c->out, " shortcut=", tbl[i].shortcut);
            sb_char(c->out, '\n');
        }
        sb_fmt(c->out, "OK LIST_COMMANDS count=%lld\n", (i64)n);
        return 1;
    }
    return NOTE_AGENT_UNHANDLED;
}

static i64 agent_resolve_line_col(const NoteDoc *doc, i64 line, i64 col, i64 *out_li) {
    i64 total = doc_total_lines(doc);
    i64 li = i64_clamp(0, line - 1, (total > 0) ? (total - 1) : 0);
    i64 pos = 0;
    i64 le = 0;
    doc_line_bounds(doc, li, &pos, &le, 0);
    for (i64 k = 1; k < col && pos < le; ++k) {
        i64 nxt = doc_step_right(doc, pos);
        if (nxt <= pos || nxt > le) break;
        pos = nxt;
    }
    if (out_li) *out_li = li;
    return pos;
}

static i32 agent_cmd_nav_edit(AgentCtx *c, NoteTab *tab) {
    Str cmd = c->argv[0];
    if (agent_is(cmd, "CURSOR")) {
        i64 off = 0;
        if (!tab || c->argc < 2 || !str_parse_i64(c->argv[1], &off)) return agent_err(c->out, "CURSOR", "invalid offset");
        doc_move_cursor(&tab->doc, off, 0);
        c->app->fast_paint.valid = 0;
        sb_fmt(c->out, "OK CURSOR %lld\n", (i64)tab->doc.cursor);
        return 1;
    }
    if (agent_is(cmd, "GOTO")) {
        i64 line = 1;
        i64 col = 1;
        if (!tab || c->argc < 2 || !str_parse_i64(c->argv[1], &line)) return agent_err(c->out, "GOTO", "invalid line");
        if (c->argc >= NOTE_AGENT_ARG_THREE && !str_parse_i64(c->argv[2], &col)) return agent_err(c->out, "GOTO", "invalid col");
        i64 li = 0;
        i64 pos = agent_resolve_line_col(&tab->doc, line, col, &li);
        doc_move_cursor(&tab->doc, pos, 0);
        c->app->fast_paint.valid = 0;
        sb_fmt(c->out, "OK GOTO line=%lld col=%lld cursor=%lld\n",
               (i64)(li + 1), (i64)(doc_col_from_offset(&tab->doc, pos) + 1), (i64)pos);
        return 1;
    }
    if (agent_is(cmd, "SELECT") || agent_is(cmd, "SELECT_ALL") || agent_is(cmd, "SELECT_LINE")) {
        b32 all = agent_is(cmd, "SELECT_ALL");
        b32 ln = agent_is(cmd, "SELECT_LINE");
        const char *tag = all ? "SELECT_ALL" : (ln ? "SELECT_LINE" : "SELECT");
        if (!tab) return agent_err(c->out, tag, "no active tab");
        if (all) doc_select_all(&tab->doc);
        else if (ln) doc_select_line(&tab->doc);
        else {
            i64 lo = 0;
            i64 hi = 0;
            if (c->argc < NOTE_AGENT_ARG_THREE || !str_parse_i64(c->argv[1], &lo) || !str_parse_i64(c->argv[2], &hi)) {
                return agent_err(c->out, tag, "invalid range");
            }
            agent_set_sel(c->app, tab, i64_clamp(0, lo, tab->doc.total_bytes), i64_clamp(0, hi, tab->doc.total_bytes));
        }
        c->app->fast_paint.valid = 0;
        i64 lo = tab->doc.cursor;
        i64 hi = tab->doc.cursor;
        (void)doc_sel_range(&tab->doc, &lo, &hi);
        sb_fmt(c->out, "OK %s lo=%lld hi=%lld\n", tag, (i64)lo, (i64)hi);
        return 1;
    }
    if (agent_is(cmd, "FIND")) {
        if (!tab || c->argc < 2 || c->argv[1].len <= 0) return agent_err(c->out, "FIND", "missing query");
        b32 prev = 0;
        b32 cs = 0;
        agent_parse_find_opts(c, 2, &cs, &prev, 0);
        i64 slo = tab->doc.cursor;
        i64 shi = tab->doc.cursor;
        (void)doc_sel_range(&tab->doc, &slo, &shi);
        i64 lo = 0;
        i64 hi = 0;
        if (!doc_find_next(&tab->doc, c->argv[1], prev ? slo : shi, cs, prev, &lo, &hi)) {
            sb_cstr(c->out, "OK FIND found=0\n");
            return 1;
        }
        agent_set_sel(c->app, tab, lo, hi);
        sb_fmt(c->out, "OK FIND found=1 lo=%lld hi=%lld line=%lld col=%lld\n", (i64)lo, (i64)hi,
               (i64)(doc_line_from_offset(&tab->doc, lo) + 1), (i64)(doc_col_from_offset(&tab->doc, lo) + 1));
        return 1;
    }
    if (agent_is(cmd, "INSERT") || agent_is(cmd, "APPEND") ||
        agent_is(cmd, "SET_TEXT") || agent_is(cmd, "PUT_TEXT")) {
        b32 is_set = agent_is(cmd, "SET_TEXT") || agent_is(cmd, "PUT_TEXT");
        const char *tag = agent_is(cmd, "PUT_TEXT") ? "PUT_TEXT"
                          : (is_set ? "SET_TEXT" : (agent_is(cmd, "APPEND") ? "APPEND" : "INSERT"));
        if (!tab || c->argc < 2) return agent_err(c->out, tag, "missing text");
        if (is_set) doc_select_all(&tab->doc);
        else if (agent_is(cmd, "APPEND")) doc_move_cursor(&tab->doc, tab->doc.total_bytes, 0);
        if (c->argv[1].len > 0 || tab->doc.has_sel) {
            (void)doc_insert_text(&tab->doc, c->argv[1], c->now, 0);
            agent_mark_edited(c->app, tab, c->now);
        }
        sb_fmt(c->out, "OK %s bytes=%lld cursor=%lld\n", tag, (i64)tab->doc.total_bytes, (i64)tab->doc.cursor);
        return 1;
    }
    if (agent_is(cmd, "DELETE") || agent_is(cmd, "DELETE_SEL")) {
        b32 is_sel = agent_is(cmd, "DELETE_SEL");
        const char *tag = is_sel ? "DELETE_SEL" : "DELETE";
        i64 del_n = 0;
        i64 a = 0;
        i64 b = 0;
        if (is_sel) {
            if (!tab) return agent_err(c->out, tag, "no active tab");
            if (doc_sel_range(&tab->doc, &a, &b)) del_n = b - a;
        } else {
            if (!tab || c->argc < NOTE_AGENT_ARG_THREE || !str_parse_i64(c->argv[1], &a) ||
                !str_parse_i64(c->argv[2], &b) || a < 0 || b < 0) return agent_err(c->out, tag, "invalid arguments");
            i64 lo = i64_clamp(0, a, tab->doc.total_bytes);
            del_n = i64_min(b, tab->doc.total_bytes - lo);
            if (del_n > 0) agent_set_sel(c->app, tab, lo, lo + del_n);
        }
        if (del_n > 0) {
            (void)doc_delete(&tab->doc, 0, c->now);
            agent_mark_edited(c->app, tab, c->now);
        }
        sb_fmt(c->out, "OK %s deleted=%lld\n", tag, (i64)del_n);
        return 1;
    }
    if (agent_is(cmd, "REPLACE") || agent_is(cmd, "REPLACE_ALL")) {
        b32 is_all = agent_is(cmd, "REPLACE_ALL");
        const char *tag = is_all ? "REPLACE_ALL" : "REPLACE";
        if (!tab || c->argc < NOTE_AGENT_ARG_THREE || c->argv[1].len <= 0) return agent_err(c->out, tag, "missing query or replacement");
        b32 cs = 0;
        agent_parse_find_opts(c, NOTE_AGENT_ARG_THREE, &cs, 0, 0);
        i32 cnt = is_all ? doc_replace_all(&tab->doc, c->argv[1], c->argv[2], cs, c->now)
                         : (doc_replace_current(&tab->doc, c->argv[1], c->argv[2], cs, c->now) ? 1 : 0);
        if (cnt > 0) agent_mark_edited(c->app, tab, c->now);
        sb_fmt(c->out, is_all ? "OK REPLACE_ALL count=%d\n" : "OK REPLACE replaced=%d\n", cnt);
        return 1;
    }
    if (agent_is(cmd, "UNDO") || agent_is(cmd, "REDO")) {
        b32 is_u = agent_is(cmd, "UNDO");
        const char *tag = is_u ? "UNDO" : "REDO";
        if (!tab) return agent_err(c->out, tag, "no active tab");
        b32 ok = is_u ? note_doc_undo(&tab->doc) : note_doc_redo(&tab->doc);
        if (ok) agent_mark_edited(c->app, tab, c->now);
        sb_fmt(c->out, "OK %s applied=%d\n", tag, ok ? 1 : 0);
        return 1;
    }
    if (agent_is(cmd, "TOGGLE_CHECKBOX")) {
        if (!tab) return agent_err(c->out, "TOGGLE_CHECKBOX", "no active tab");
        i64 line = doc_line_from_offset(&tab->doc, tab->doc.cursor) + 1;
        if (c->argc >= 2 && !str_parse_i64(c->argv[1], &line)) return agent_err(c->out, "TOGGLE_CHECKBOX", "invalid line");
        i64 li = i64_clamp(0, line - 1, doc_total_lines(&tab->doc) - 1);
        b32 ok = doc_toggle_markdown_checkbox(&tab->doc, li, c->now);
        if (ok) agent_mark_edited(c->app, tab, c->now);
        sb_fmt(c->out, "OK TOGGLE_CHECKBOX line=%lld toggled=%d\n", (i64)(li + 1), ok ? 1 : 0);
        return 1;
    }
    if (agent_is(cmd, "EMBED_IMAGE")) {
        if (!tab || c->argc < 2 || c->argv[1].len <= 0) return agent_err(c->out, "EMBED_IMAGE", "missing path");
        if (!note_app_embed_md_image(c->app, tab, str_to_cstr(c->a, c->argv[1]), c->now)) return agent_err(c->out, "EMBED_IMAGE", "failed");
        agent_mark_edited(c->app, tab, c->now);
        sb_cstr(c->out, "OK EMBED_IMAGE\n");
        return 1;
    }
    return NOTE_AGENT_UNHANDLED;
}

static i32 agent_cmd_app(AgentCtx *c, NoteTab *tab, b32 *out_quit) {
    static const AgentEnumMap kThemes[] = {
        { "dark", THEME_DARK }, { "slate", THEME_DARK }, { "slate_dark", THEME_DARK },
        { "light", THEME_LIGHT }, { "paper", THEME_LIGHT }, { "paper_light", THEME_LIGHT },
        { "midnight", THEME_MIDNIGHT }, { "high_contrast", THEME_HIGH_CONTRAST }, { "hc", THEME_HIGH_CONTRAST },
    };
    static const AgentEnumMap kMargins[] = {
        { "off", NOTE_MARGIN_OFF }, { "auto", NOTE_MARGIN_AUTO }, { "compact", NOTE_MARGIN_COMPACT },
        { "balanced", NOTE_MARGIN_BALANCED }, { "wide", NOTE_MARGIN_WIDE },
    };
    Str cmd = c->argv[0];
    NoteApp *app = c->app;
    if (agent_is(cmd, "QUIT")) {
        if (out_quit) *out_quit = 1;
        sb_cstr(c->out, "OK QUIT\n");
        return 1;
    }
    if (agent_is(cmd, "CMD")) {
        if (c->argc < 2) return agent_err(c->out, "CMD", "missing command");
        StrBuf jsb = sb_from_buf(arena_push_raw(c->a, char, NOTE_AGENT_CMD_JOIN_CAP), NOTE_AGENT_CMD_JOIN_CAP);
        for (i32 i = 1; i < c->argc; ++i) {
            if (i > 1) sb_char(&jsb, ' ');
            sb_str(&jsb, c->argv[i]);
        }
        NoteCmdId cid = agent_find_cmd_id(str_make(jsb.buf, jsb.len));
        if (cid == CMD_NONE) return agent_err(c->out, "CMD", "unknown command");
        i32 prev_tab = app->active_tab;
        b32 swap_tab = (c->tab_scoped && c->target_tab >= 0 &&
                        c->target_tab < app->tab_count && c->target_tab != prev_tab) ? 1 : 0;
        if (swap_tab) app->active_tab = c->target_tab;
        b32 ok = note_cmd_exec(app, cid, c->now);
        if (swap_tab && app->tab_count > 0) {
            app->active_tab = i32_clamp(0, prev_tab, app->tab_count - 1);
            note_app_sync_window_title(app);
        }
        app->fast_paint.valid = 0;
        sb_fmt(c->out, ok ? "OK CMD id=%u\n" : "ERR CMD id=%u failed\n", (u32)cid);
        return ok ? 1 : 0;
    }
    b32 is_put_set = agent_is(cmd, "PUT_SETTING");
    if (!agent_is(cmd, "SET") && !is_put_set) return NOTE_AGENT_UNHANDLED;
    const char *set_tag = is_put_set ? "PUT_SETTING" : "SET";
    if (c->argc < NOTE_AGENT_ARG_THREE) return agent_err(c->out, set_tag, "missing key or value");
    Str key = c->argv[1];
    Str val = c->argv[2];
    b32 bv = 0;
    i64 iv = 0;
    f32 fv = 0.0f;
    u32 ev = 0;
    SynLang lang = SYN_LANG_PLAIN;
    b32 lang_auto = 0;
    b32 cfg_dirty = 0;
    b32 ok = 1;
    struct { const char *k1; const char *k2; b32 *dst; } bools[] = {
        { "word_wrap", 0, &app->word_wrap }, { "line_numbers", "show_line_numbers", &app->show_line_numbers },
        { "whitespace", "show_whitespace", &app->show_whitespace }, { "syntax", "syntax_highlight", &app->syntax_highlight },
        { "auto_indent", 0, &app->auto_indent }, { "smart_wrap_selection", 0, &app->smart_wrap_selection },
        { "use_spaces", 0, &app->use_spaces }, { "scroll_smooth", 0, &app->scroll_smooth },
    };
    b32 hit_bool = 0;
    for (isize i = 0; i < countof(bools); ++i) {
        if ((agent_is(key, bools[i].k1) || (bools[i].k2 && agent_is(key, bools[i].k2))) && agent_parse_bool(val, &bv)) {
            *bools[i].dst = bv;
            hit_bool = 1;
            cfg_dirty = 1;
            break;
        }
    }
    if (hit_bool) {
    } else if (agent_is(key, "theme") && agent_parse_enum(val, kThemes, countof(kThemes), THEME_COUNT, &ev)) note_app_set_theme(app, (ThemeId)ev);
    else if ((agent_is(key, "editor_font") || agent_is(key, "code_font")) && val.len > 0) {
        b32 is_code = agent_is(key, "code_font");
        const char *fc = str_to_cstr(c->a, val);
        char *dst = is_code ? app->code_font : app->editor_font;
        if (is_code) note_app_set_code_font(app, fc);
        else note_app_set_editor_font(app, fc);
        if (!cstr_eq(dst, fc)) {
            cstr_copy_cstr(dst, OS_FONT_NAME_CAP, fc);
            note_app_mark_config_dirty(app, 1, c->now);
        }
    } else if (agent_is(key, "font_size") && str_parse_i64(val, &iv)) note_app_set_editor_font_size(app, (i32)iv);
    else if (agent_is(key, "tab_width") && str_parse_i64(val, &iv)) {
        app->tab_width = i32_clamp(NOTE_TAB_MIN, (i32)iv, NOTE_TAB_MAX);
        cfg_dirty = 1;
    } else if ((agent_is(key, "wide_margin") || agent_is(key, "margin")) &&
               agent_parse_enum(val, kMargins, countof(kMargins), NOTE_MARGIN_COUNT, &ev)) note_app_set_margin(app, (NoteMarginMode)ev);
    else if ((agent_is(key, "md_wysiwyg") || agent_is(key, "wysiwyg")) && tab && agent_parse_bool(val, &bv)) {
        tab->md_wysiwyg = bv;
        note_app_save_file_pref(app, tab, FPREF_WYSIWYG);
    } else if (agent_is(key, "lang") && tab && agent_parse_lang(val, &lang, &lang_auto)) {
        tab->lang_manual = lang_auto ? 0 : 1;
        if (lang_auto) {
            note_app_clear_file_pref_field(app, tab, FPREF_LANG);
            note_app_refresh_tab_meta(app, tab);
        } else {
            tab->lang = lang;
            note_app_save_file_pref(app, tab, FPREF_LANG);
        }
    } else if (agent_is(key, "restore_session") && agent_parse_bool(val, &bv)) note_app_set_restore_session(app, bv);
    else if (agent_is(key, "agent_ipc") && agent_parse_bool(val, &bv)) note_app_set_agent_ipc(app, bv);
    else if (agent_is(key, "zoom") && str_parse_f32(val, &fv)) {
        app->zoom = f32_clamp(app->tw.zoom_min, fv, app->tw.zoom_max);
        cfg_dirty = 1;
    } else ok = 0;
    if (!ok) return agent_err(c->out, set_tag, "invalid key or value");
    if (cfg_dirty) note_app_mark_config_dirty(app, 0, c->now);
    app->fast_paint.valid = 0;
    sb_fmt(c->out, "OK %s %.*s\n", set_tag, (i32)key.len, key.cdata);
    return 1;
}

#include "app/note_agent_ext.h"
#include "app/note_agent_adv.h"
#include "app/note_agent_ckpt.h"
#include "app/note_agent_diff.h"

/* ---- Public Entry Points (Batch Executor & Headless Stdio Loop) ---- */

static b32 note_agent_exec_batch_ex(NoteApp *app, Str batch, StrBuf *out, b32 *out_quit,
                                    f64 now_sec, const u32 *live_px, i32 live_w, i32 live_h) {
    if (!app || !out) return 0;
    if (out_quit) *out_quit = 0;
    if (now_sec <= 0.0) now_sec = os_now_sec();
    app->last_time_sec = now_sec;
    b32 all_ok = 1;
    isize pos = 0;
    Str cmd_slice = STR_EMPTY;
    AgentPatchBuf patch = {0};
    while (agent_next_cmd_slice(batch, &pos, &cmd_slice, 0)) {
        if (agent_is(cmd_slice, "END")) break;
        ArenaTemp scratch = scratch_begin(0, 0);
        Str *argv = arena_push(scratch.arena, Str, NOTE_AGENT_MAX_ARGS);
        i32 argc = 0;
        if (!agent_tokenize_cmd(scratch.arena, cmd_slice, argv, NOTE_AGENT_MAX_ARGS, &argc)) {
            all_ok = agent_err(out, "PARSE", "unterminated quote or literal");
            scratch_end(scratch);
            continue;
        }
        b32 quit_now = 0;
        if (argc > 0) {
            i32 target_tab = app->active_tab;
            b32 tab_scoped = 0;
            if (!agent_extract_tab_scope(app, &argv, &argc, &target_tab, &tab_scoped, out)) {
                all_ok = 0;
                scratch_end(scratch);
                continue;
            }
            AgentCtx ctx = { app, scratch.arena, argv, argc, now_sec, out,
                             live_px, live_w, live_h, &patch, target_tab, tab_scoped };
            NoteTab *tab = (target_tab >= 0 && target_tab < app->tab_count) ? &app->tabs[target_tab] : 0;
            i32 res = agent_cmd_files(&ctx, tab);
            if (res == NOTE_AGENT_UNHANDLED) res = agent_cmd_read(&ctx, tab);
            if (res == NOTE_AGENT_UNHANDLED) res = agent_cmd_nav_edit(&ctx, tab);
            if (res == NOTE_AGENT_UNHANDLED) res = agent_cmd_app(&ctx, tab, &quit_now);
            if (res == NOTE_AGENT_UNHANDLED) res = agent_cmd_ext(&ctx, tab);
            if (res == NOTE_AGENT_UNHANDLED) res = agent_cmd_adv(&ctx, tab);
            if (res == NOTE_AGENT_UNHANDLED) res = agent_cmd_ckpt(&ctx, tab);
            if (res == NOTE_AGENT_UNHANDLED) res = agent_cmd_diff_mode(&ctx, tab);
            if (res == NOTE_AGENT_UNHANDLED) {
                sb_fmt(out, "ERR %.*s unknown command\n", (i32)argv[0].len, argv[0].cdata);
                res = 0;
            }
            if (res == 0) all_ok = 0;
        }
        scratch_end(scratch);
        if (quit_now) {
            if (out_quit) *out_quit = 1;
            break;
        }
    }
    agent_patch_free(&patch);
    sb_cstr(out, "END\n");
    return all_ok;
}

static b32 note_agent_exec_batch(NoteApp *app, Str batch, StrBuf *out, b32 *out_quit, f64 now_sec) {
    return note_agent_exec_batch_ex(app, batch, out, out_quit, now_sec, 0, 0, 0);
}

static i32 note_agent_run_stdio(NoteApp *app) {
    if (!app) return 1;
    isize rx_cap = NOTE_AGENT_STDIO_INIT;
    isize rx_len = 0;
    u8 *rx_buf = (u8 *)os_mem_alloc((usize)rx_cap);
    char *out_mem = (char *)os_mem_alloc((usize)NOTE_AGENT_OUT_CAP);
    if (!rx_buf || !out_mem) {
        os_mem_free(rx_buf);
        os_mem_free(out_mem);
        return 1;
    }
    b32 quit = 0;
    b32 eof = 0;
    while (!quit) {
        isize blen = 0;
        isize con = 0;
        while (!quit && agent_find_batch_end(rx_buf, rx_len, eof, &blen, &con)) {
            StrBuf out_sb = sb_from_buf(out_mem, NOTE_AGENT_OUT_CAP);
            (void)note_agent_exec_batch(app, str_make(rx_buf, blen), &out_sb, &quit, os_now_sec());
            if (!os_stdio_write(out_sb.buf, out_sb.len)) quit = 1;
            rx_len = (con >= rx_len) ? 0 : (rx_len - con);
            if (rx_len > 0) mem_move(rx_buf, rx_buf + con, (usize)rx_len);
        }
        if (quit || eof) break;
        if (rx_cap - rx_len < NOTE_AGENT_STDIO_CHUNK) {
            isize ncap = isize_min(rx_cap * 2, (isize)NOTE_AGENT_STDIO_MAX);
            if (ncap <= rx_len) {
                Str err_msg = STR("ERR STREAM input batch too large\nEND\n");
                (void)os_stdio_write(err_msg.data, err_msg.len);
                rx_len = 0;
                continue;
            }
            u8 *nb = (u8 *)os_mem_realloc(rx_buf, (usize)ncap);
            if (!nb) break;
            rx_buf = nb;
            rx_cap = ncap;
        }
        isize got = os_stdio_read(rx_buf + rx_len, isize_min((isize)NOTE_AGENT_STDIO_CHUNK, rx_cap - rx_len));
        if (got <= 0) eof = 1;
        else rx_len += got;
    }
    os_mem_free(out_mem);
    os_mem_free(rx_buf);
    return 0;
}
