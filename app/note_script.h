#pragma once

/*
 * app/note_script.h — Unified `.ndscript` Input Script & Assertion Engine (Pure C11).
 *
 * Drives real OS_Input frames (clicks, drags, keys, UTF-8 typing, widget lookups,
 * viewport resizes, PNG snapshots, and state/text assertions) while forwarding any
 * unknown command directly to note_agent_exec_batch_ex().
 *
 * Reusable across headless verification (app/verify_ui.c with BASE_UI_VERIFY=1)
 * and live/headless app runs (app/note_main.c --script / --play-script).
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_agent.h"

enum {
    NS_ERR_CAP         = 256,
    NS_MAX_FILE_BYTES  = 4 * 1024 * 1024,
    NS_AGENT_OUT_CAP   = 65536,
    NS_DEF_DT_MS       = 16,
    NS_DEF_DRAG_STEPS  = 6,
    NS_MAX_DRAG_STEPS  = 128,
    NS_MAX_STEP_FRAMES = 2000,
    NS_MIN_W           = 320,
    NS_MAX_W           = 3840,
    NS_MIN_H           = 240,
    NS_MAX_H           = 2160,
    NS_ARG_TWO         = 2,
    NS_ARG_THREE       = 3,
    NS_ARG_FOUR        = 4,
    NS_ARG_FIVE        = 5,
    NS_ARG_SIX         = 6,
    NS_ARG_SEVEN       = 7,
    NS_ERR_SNIP_MAX    = 48,
    NS_VAL_BUF_CAP     = 192,
    NS_UTF8_2B_MASK    = 0xC0u,
    NS_UTF8_CONT_VAL   = 0x80u,
};

static const f64 NS_MS_TO_SEC   = 0.001;
static const f64 NS_DEF_DT_SEC  = 0.016;
static const f32 NS_DEF_SCALE   = 1.0f;
static const f32 NS_MIN_SCALE   = 0.25f;
static const f32 NS_MAX_SCALE   = 4.0f;

typedef struct {
    void *ctx;
    void (*step_frame)(void *ctx, NoteApp *app, OS_Input *inp, f64 dt_sec);
    b32  (*resize_viewport)(void *ctx, i32 w, i32 h, f32 zoom, f32 dpi);
    b32  (*find_widget)(void *ctx, Str label_or_id, Rect *out_rect);
    b32  (*snap_png)(void *ctx, NoteApp *app, const char *path, const Rect *crop);
    void (*on_reset)(void *ctx, NoteApp *app, OS_Input *inp);
} NoteScriptHost;

typedef struct {
    char           path[PATH_CAP];
    u8            *src;
    isize          src_len;
    b32            owns_src;
    isize          pos;
    i32            line_no;
    i32            cmd_line;
    i32            cmds_run;
    b32            done;
    b32            failed;
    b32            quit_requested;
    f64            now_sec;
    OS_Input       inp;
    NoteScriptHost host;
    char           err[NS_ERR_CAP];
} NoteScriptState;

/* ---- Diagnostics & Enum Name Tables ---- */

static b32 ns_fail(NoteScriptState *st, const char *fmt, ...) BASE_PRINTF(2, 3);
static b32 ns_fail(NoteScriptState *st, const char *fmt, ...) {
    if (!st) return 0;
    st->failed = 1;
    st->done = 1;
    char msg[NS_ERR_CAP];
    va_list ap;
    va_start(ap, fmt);
    (void)cstr_vfmt(msg, (isize)sizeof(msg), fmt, ap);
    va_end(ap);
    cstr_fmt(st->err, (isize)sizeof(st->err), "%s:%d: %s",
             st->path[0] ? st->path : "<script>", st->cmd_line, msg);
    return 0;
}

static const char *ns_focus_name(NoteFocusKind fk) {
    static const char *const kNames[] = {
        [FOCUS_EDITOR]           = "editor",
        [FOCUS_FIND]             = "find",
        [FOCUS_REPLACE]          = "replace",
        [FOCUS_GOTO]             = "goto",
        [FOCUS_FONT_SEARCH]      = "font_search",
        [FOCUS_UPDATER_URL]      = "updater_url",
        [FOCUS_PALETTE]          = "palette",
        [FOCUS_KEYBIND_SEARCH]   = "keybind_search",
        [FOCUS_UPDATER_FALLBACK] = "updater_fallback",
    };
    return (fk < (NoteFocusKind)countof(kNames) && kNames[fk]) ? kNames[fk] : "unknown";
}

static const char *ns_popover_name(NotePopoverKind pk) {
    static const char *const kNames[] = {
        [POP_NONE]          = "none",
        [POP_SETTINGS]      = "settings",
        [POP_TOOLS]         = "tools",
        [POP_RECENT]        = "recent",
        [POP_LANG]          = "lang",
        [POP_EOL]           = "eol",
        [POP_UPDATER]       = "updater",
        [POP_CONFIRM_CLOSE] = "confirm_close",
        [POP_CONTEXT]       = "context",
        [POP_INDENT]        = "indent",
        [POP_HELP]          = "help",
        [POP_PALETTE]       = "palette",
        [POP_KEYBINDS]      = "keybinds",
        [POP_MENU_FILE]     = "menu_file",
        [POP_MENU_EDIT]     = "menu_edit",
        [POP_MENU_VIEW]     = "menu_view",
        [POP_MENU_HELP]     = "menu_help",
        [POP_CHANGELOG]     = "changelog",
        [POP_COMPARE]       = "compare",
    };
    return (pk < (NotePopoverKind)countof(kNames) && kNames[pk]) ? kNames[pk] : "unknown";
}

static b32 ns_parse_mbtn(Str s, OS_MouseBtn *out) {
    if (agent_is(s, "left")) {
        *out = OS_MBTN_LEFT;
        return 1;
    }
    if (agent_is(s, "middle")) {
        *out = OS_MBTN_MIDDLE;
        return 1;
    }
    if (agent_is(s, "right")) {
        *out = OS_MBTN_RIGHT;
        return 1;
    }
    return 0;
}

static b32 ns_parse_key_combo(Str s, OS_Key *out_key, u32 *out_mods) {
    b32 unbound = 0;
    if (note_keybinds_parse(s, out_key, out_mods, &unbound) && !unbound && *out_key != OS_KEY_NONE) {
        return 1;
    }
    u32 mods = 0;
    Str rem = str_trim(s);
    while (rem.len > 1) {
        isize plus = IDX_NONE;
        for (isize i = 0; i < rem.len; ++i) {
            if (rem.data[i] == '+') {
                plus = i;
                break;
            }
        }
        if (plus <= 0) break;
        Str tok = str_trim(str_slice(rem, 0, plus));
        u32 prev = mods;
        if (!agent_parse_mod_token(tok, &mods) || mods == prev) break;
        rem = str_trim(str_slice(rem, plus + 1, rem.len));
    }
    OS_Key k = agent_is(rem, "f10") ? OS_KEY_F10 : agent_parse_key_name(rem);
    if (k == OS_KEY_NONE) return 0;
    *out_key = k;
    *out_mods = mods;
    return 1;
}

/* ---- Input & Frame Stepping ---- */

static void ns_reset_input(NoteScriptState *st) {
    i32 ww = st->inp.win_w;
    i32 wh = st->inp.win_h;
    mem_zero(&st->inp, sizeof(st->inp));
    st->inp.win_w = ww;
    st->inp.win_h = wh;
    st->inp.mouse_x = IDX_NONE;
    st->inp.mouse_y = IDX_NONE;
    st->inp.focused = 1;
    st->inp.visible = 1;
    st->inp.mouse_in_window = 1;
    st->inp.refresh_hz = OS_HZ_DEFAULT;
}

static void ns_clear_edge_input(OS_Input *inp) {
    for (i32 i = 0; i < (i32)OS_MBTN_COUNT; ++i) {
        inp->btn_pressed[i] = 0;
        inp->btn_released[i] = 0;
    }
    inp->scroll_x = 0.0f;
    inp->scroll_y = 0.0f;
    inp->key_count = 0;
    inp->text_len = 0;
    inp->ime_changed = 0;
}

static void ns_step_one(NoteScriptState *st, NoteApp *app, f64 dt_sec) {
    if (dt_sec < 0.0) dt_sec = 0.0;
    st->now_sec += dt_sec;
    st->inp.focused = 1;
    st->inp.visible = 1;
    st->inp.mouse_in_window = 1;
    if (st->host.step_frame) {
        st->host.step_frame(st->host.ctx, app, &st->inp, dt_sec);
    }
    ns_clear_edge_input(&st->inp);
}

static void ns_click_at(NoteScriptState *st, NoteApp *app, i32 x, i32 y, OS_MouseBtn btn) {
    st->inp.mouse_x = x;
    st->inp.mouse_y = y;
    st->inp.btn_down[btn] = 1;
    st->inp.btn_pressed[btn] = 1;
    ns_step_one(st, app, NS_DEF_DT_SEC);
    st->inp.btn_down[btn] = 0;
    st->inp.btn_released[btn] = 1;
    ns_step_one(st, app, NS_DEF_DT_SEC);
}

/* ---- Line-Accurate Command Scanner ---- */

static b32 ns_next_cmd(NoteScriptState *st, Str *out_cmd, i32 *out_line, b32 *out_unterm) {
    Str stream = str_make(st->src, st->src_len);
    isize pos = st->pos;
    i32 line = st->line_no;
    if (out_unterm) *out_unterm = 0;

    while (pos < stream.len) {
        while (pos < stream.len && (stream.data[pos] == ';' || ascii_is_space(stream.data[pos]))) {
            if (stream.data[pos] == '\n') line++;
            pos++;
        }
        if (pos >= stream.len) break;
        if (stream.data[pos] == '#') {
            while (pos < stream.len && stream.data[pos] != '\n') pos++;
            continue;
        }
        isize start = pos;
        isize min_end = start;
        i32 cmd_line = line;
        i32 qmode = OS_IPC_Q_NONE;
        b32 at_tok = 1;
        b32 trunc = 0;

        while (pos < stream.len) {
            u8 ch = stream.data[pos];
            if (qmode == OS_IPC_Q_DBL) {
                if (ch == '\\' && pos + 1 < stream.len) {
                    if (stream.data[pos + 1] == '\n') line++;
                    pos += NS_ARG_TWO;
                    continue;
                }
                if (ch == '\n') line++;
                if (ch == '"') qmode = OS_IPC_Q_NONE;
                pos++;
                continue;
            }
            if (qmode == OS_IPC_Q_SINGLE) {
                if (ch == '\'') {
                    if (pos + 1 < stream.len && stream.data[pos + 1] == '\'') {
                        pos += NS_ARG_TWO;
                        continue;
                    }
                    qmode = OS_IPC_Q_NONE;
                }
                if (ch == '\n') line++;
                pos++;
                continue;
            }
            if (qmode == OS_IPC_Q_RAW) {
                if (ch == '\n') line++;
                if (ch == '"') qmode = OS_IPC_Q_NONE;
                pos++;
                continue;
            }
            if (at_tok && (ch == 'r' || ch == 'R') && pos + 1 < stream.len && stream.data[pos + 1] == '"') {
                qmode = OS_IPC_Q_RAW;
                at_tok = 0;
                pos += NS_ARG_TWO;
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
                    for (isize k = pos; k < doff + dlen; ++k) {
                        if (stream.data[k] == '\n') line++;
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
        if (pos < stream.len && (stream.data[pos] == ';' || stream.data[pos] == '\n' || stream.data[pos] == '\r')) {
            if (stream.data[pos] == '\n') line++;
            pos++;
        }
        st->pos = pos;
        st->line_no = line;
        if (out_unterm) *out_unterm = (qmode != OS_IPC_Q_NONE || trunc) ? 1 : 0;
        if (end <= start) continue;
        *out_cmd = str_make(stream.data + start, end - start);
        if (out_line) *out_line = cmd_line;
        return 1;
    }
    st->pos = pos;
    st->line_no = line;
    *out_cmd = STR_EMPTY;
    return 0;
}

/* ---- State & Text Assertions ---- */

static b32 ns_eval_state_key(const NoteApp *app, Str key, b32 *out_is_num,
                             i64 *out_num, char *str_buf, isize str_cap) {
    const NoteTab *tab = (app && app->tabs && app->active_tab >= 0 && app->active_tab < app->tab_count)
                             ? &app->tabs[app->active_tab]
                             : 0;
    *out_is_num = 1;
    *out_num = 0;
    str_buf[0] = 0;

    if (agent_is(key, "lines")) {
        *out_num = tab ? doc_total_lines(&tab->doc) : 0;
    } else if (agent_is(key, "bytes")) {
        *out_num = tab ? tab->doc.total_bytes : 0;
    } else if (agent_is(key, "cursor")) {
        *out_num = tab ? tab->doc.cursor : 0;
    } else if (agent_is(key, "line")) {
        *out_num = tab ? (doc_line_from_offset(&tab->doc, tab->doc.cursor) + 1) : 0;
    } else if (agent_is(key, "col")) {
        *out_num = tab ? (doc_col_from_offset(&tab->doc, tab->doc.cursor) + 1) : 0;
    } else if (agent_is(key, "dirty")) {
        *out_num = (tab && tab->doc.dirty) ? 1 : 0;
    } else if (agent_is(key, "word_wrap")) {
        *out_num = app->word_wrap ? 1 : 0;
    } else if (agent_is(key, "tab_count")) {
        *out_num = (i64)app->tab_count;
    } else if (agent_is(key, "active_tab")) {
        *out_num = (i64)app->active_tab;
    } else if (agent_is(key, "top_line")) {
        *out_num = tab ? tab->top_line : 0;
    } else if (agent_is(key, "md_wysiwyg")) {
        *out_num = (tab && tab->md_wysiwyg) ? 1 : 0;
    } else if (agent_is(key, "save_toast")) {
        *out_num = app->save_toast.active ? 1 : 0;
    } else if (agent_is(key, "find_open")) {
        *out_num = app->find_open ? 1 : 0;
    } else if (agent_is(key, "replace_open")) {
        *out_num = app->replace_open ? 1 : 0;
    } else if (agent_is(key, "distraction_free")) {
        *out_num = app->distraction_free ? 1 : 0;
    } else {
        *out_is_num = 0;
        if (agent_is(key, "focus")) {
            cstr_copy_cstr(str_buf, str_cap, ns_focus_name(app->focus));
        } else if (agent_is(key, "popover")) {
            cstr_copy_cstr(str_buf, str_cap, ns_popover_name(app->popover));
        } else if (agent_is(key, "theme")) {
            cstr_copy_cstr(str_buf, str_cap, note_app_theme(app)->id);
        } else if (agent_is(key, "status")) {
            cstr_copy_cstr(str_buf, str_cap, app->status_msg);
        } else {
            return 0;
        }
    }
    return 1;
}

static b32 ns_exec_expect_state(NoteScriptState *st, NoteApp *app, const Str *argv, i32 argc) {
    if (argc < NS_ARG_FOUR) return ns_fail(st, "EXPECT_STATE requires <key> <op> <val>");
    Str key = argv[1];
    Str op = argv[NS_ARG_TWO];
    Str val = argv[NS_ARG_THREE];
    b32 is_num = 0;
    i64 act_n = 0;
    char act_s[NS_VAL_BUF_CAP];
    if (!ns_eval_state_key(app, key, &is_num, &act_n, act_s, (isize)sizeof(act_s))) {
        return ns_fail(st, "EXPECT_STATE unknown key '%.*s'", (i32)key.len, key.cdata);
    }

    b32 pass = 0;
    if (is_num) {
        cstr_fmt(act_s, (isize)sizeof(act_s), "%lld", (i64)act_n);
        if (str_eq(op, STR("contains"))) {
            pass = str_contains_nocase(str_from_cstr(act_s), val);
        } else {
            i64 want_n = 0;
            b32 bv = 0;
            if (!str_parse_i64(val, &want_n)) {
                if (!agent_parse_bool(val, &bv)) {
                    return ns_fail(st, "EXPECT_STATE invalid numeric value '%.*s'", (i32)val.len, val.cdata);
                }
                want_n = bv ? 1 : 0;
            }
            if (str_eq(op, STR("=="))) pass = (act_n == want_n);
            else if (str_eq(op, STR("!="))) pass = (act_n != want_n);
            else if (str_eq(op, STR(">="))) pass = (act_n >= want_n);
            else if (str_eq(op, STR("<="))) pass = (act_n <= want_n);
            else if (str_eq(op, STR(">"))) pass = (act_n > want_n);
            else if (str_eq(op, STR("<"))) pass = (act_n < want_n);
            else return ns_fail(st, "EXPECT_STATE unknown operator '%.*s'", (i32)op.len, op.cdata);
        }
    } else {
        Str act = str_from_cstr(act_s);
        if (str_eq(op, STR("=="))) pass = str_eq_nocase(act, val);
        else if (str_eq(op, STR("!="))) pass = !str_eq_nocase(act, val);
        else if (str_eq(op, STR("contains"))) pass = str_contains_nocase(act, val);
        else return ns_fail(st, "EXPECT_STATE unsupported string op '%.*s'", (i32)op.len, op.cdata);
    }

    if (!pass) {
        return ns_fail(st, "EXPECT_STATE %.*s %.*s '%.*s' failed (actual='%s')",
                       (i32)key.len, key.cdata, (i32)op.len, op.cdata,
                       (i32)val.len, val.cdata, act_s);
    }
    return 1;
}

static b32 ns_exec_expect_text_or_line(NoteScriptState *st, NoteApp *app, Arena *a,
                                       const Str *argv, i32 argc, b32 is_line) {
    NoteTab *tab = note_app_active_tab(app);
    if (!tab) return ns_fail(st, "no active tab");

    if (is_line) {
        i64 ln = 0;
        if (argc < NS_ARG_THREE || !str_parse_i64(argv[1], &ln) || ln < 1) {
            return ns_fail(st, "EXPECT_LINE requires <line_1based> <expected>");
        }
        i64 total = doc_total_lines(&tab->doc);
        if (ln > total) {
            return ns_fail(st, "EXPECT_LINE line %lld out of range (total=%lld)", (i64)ln, (i64)total);
        }
        i64 ls = 0;
        i64 le = 0;
        doc_line_bounds(&tab->doc, ln - 1, &ls, &le, 0);
        i64 llen = i64_max(0, le - ls);
        u8 *buf = arena_push_raw(a, u8, (isize)llen + 1);
        i64 got = doc_read_line(&tab->doc, ln - 1, buf, llen + 1, 0, 0);
        Str actual = str_make(buf, (isize)got);
        Str want = argv[NS_ARG_TWO];
        if (!str_eq(actual, want)) {
            return ns_fail(st, "EXPECT_LINE %lld mismatch: got '%.*s' want '%.*s'",
                           (i64)ln, (i32)isize_min(actual.len, NS_ERR_SNIP_MAX), actual.cdata,
                           (i32)isize_min(want.len, NS_ERR_SNIP_MAX), want.cdata);
        }
        return 1;
    }

    if (argc < NS_ARG_TWO) return ns_fail(st, "EXPECT_TEXT requires <expected>");
    i64 total_b = tab->doc.total_bytes;
    u8 *buf = (total_b > 0) ? (u8 *)os_mem_alloc((usize)total_b + 1u) : 0;
    i64 got = (total_b > 0 && buf) ? doc_read_bytes(&tab->doc, 0, buf, total_b) : 0;
    Str actual = (buf && got > 0) ? str_make(buf, (isize)got) : STR_EMPTY;
    Str want = argv[1];
    b32 ok = str_eq(actual, want);
    if (!ok) {
        ns_fail(st, "EXPECT_TEXT mismatch: got '%.*s' (%lld B) want '%.*s' (%lld B)",
                (i32)isize_min(actual.len, NS_ERR_SNIP_MAX), actual.cdata ? actual.cdata : "",
                (i64)actual.len, (i32)isize_min(want.len, NS_ERR_SNIP_MAX), want.cdata, (i64)want.len);
    }
    os_mem_free(buf);
    return ok;
}

/* ---- Input & UI Commands ---- */

static b32 ns_exec_type(NoteScriptState *st, NoteApp *app, Str text) {
    isize off = 0;
    if (text.len <= 0) {
        ns_step_one(st, app, NS_DEF_DT_SEC);
        return 1;
    }
    while (off < text.len) {
        isize rem = text.len - off;
        isize chunk = isize_min(rem, (isize)OS_INPUT_TEXT_CAP);
        if (chunk < rem) {
            while (chunk > 1 && (text.data[off + chunk] & NS_UTF8_2B_MASK) == NS_UTF8_CONT_VAL) {
                chunk--;
            }
        }
        mem_copy(st->inp.text_utf8, text.data + off, (usize)chunk);
        st->inp.text_len = chunk;
        ns_step_one(st, app, NS_DEF_DT_SEC);
        off += chunk;
    }
    return 1;
}

static b32 ns_exec_reset(NoteScriptState *st, NoteApp *app) {
    ns_reset_input(st);
    st->now_sec = os_now_sec();
    if (st->host.on_reset) {
        st->host.on_reset(st->host.ctx, app, &st->inp);
    } else if (app) {
        note_app_close_popover(app, 0);
        note_diff_close(app);
        note_overlays_clear(app);
        app->find_open = 0;
        app->replace_open = 0;
        app->goto_open = 0;
        app->distraction_free = 0;
        app->classic_menus = 1;
        app->theme_id = THEME_DARK;
        app->word_wrap = 1;
        app->show_line_numbers = 1;
        app->syntax_highlight = 1;
        app->wide_margin = NOTE_MARGIN_OFF;
        app->zoom = NS_DEF_SCALE;
        app->focus = FOCUS_EDITOR;
        while (app->tab_count > 1) note_app_close_tab(app, app->tab_count - 1, 1);
        NoteTab *t = note_app_active_tab(app);
        if (t) {
            doc_set_text_mem(&t->doc, STR_EMPTY);
            t->doc.dirty = 0;
            t->md_wysiwyg = 0;
            t->lang = SYN_LANG_PLAIN;
            t->top_line = 0;
            t->scroll_x = 0;
        }
        app->fast_paint.valid = 0;
    }
    ns_step_one(st, app, NS_DEF_DT_SEC);
    return 1;
}

static b32 ns_exec_snap(NoteScriptState *st, NoteApp *app, Arena *a, const Str *argv, i32 argc) {
    if (argc < NS_ARG_TWO || argv[1].len <= 0) return ns_fail(st, "SNAP requires <path> [region|x y w h]");
    const char *path = str_to_cstr(a, argv[1]);
    Rect crop = {0};
    const Rect *crop_ptr = 0;
    if (argc == NS_ARG_THREE) {
        Str reg = argv[NS_ARG_TWO];
        if (agent_is(reg, "editor")) crop = app->anchors.editor_rect;
        else if (agent_is(reg, "toolbar")) crop = app->anchors.toolbar_rect;
        else if (agent_is(reg, "status")) crop = app->anchors.status_rect;
        else if (agent_is(reg, "tabs")) crop = app->anchors.tabs_rect;
        else return ns_fail(st, "SNAP unknown region '%.*s'", (i32)reg.len, reg.cdata);
        crop_ptr = &crop;
    } else if (argc == NS_ARG_SIX) {
        i64 r[NS_ARG_FOUR];
        for (i32 i = 0; i < NS_ARG_FOUR; ++i) {
            if (!str_parse_i64(argv[NS_ARG_TWO + i], &r[i])) return ns_fail(st, "SNAP invalid crop rect");
        }
        if (r[NS_ARG_TWO] <= 0 || r[NS_ARG_THREE] <= 0) return ns_fail(st, "SNAP crop w/h must be > 0");
        crop = rect_make((i32)r[0], (i32)r[1], (i32)r[NS_ARG_TWO], (i32)r[NS_ARG_THREE]);
        crop_ptr = &crop;
    } else if (argc != NS_ARG_TWO) {
        return ns_fail(st, "SNAP invalid argument count");
    }

    b32 ok = st->host.snap_png
                 ? st->host.snap_png(st->host.ctx, app, path, crop_ptr)
                 : note_app_save_frame_png_rect(app, 0, 0, 0, crop_ptr, path, 0, 0, 0);
    if (!ok) return ns_fail(st, "SNAP failed writing '%s'", path);
    return 1;
}

static b32 ns_exec_agent_fallback(NoteScriptState *st, NoteApp *app, Str cmd_slice) {
    char *out_mem = (char *)os_mem_alloc((usize)NS_AGENT_OUT_CAP);
    if (!out_mem) return ns_fail(st, "out of memory for agent command");
    StrBuf out_sb = sb_from_buf(out_mem, NS_AGENT_OUT_CAP);
    b32 quit = 0;
    b32 ok = note_agent_exec_batch_ex(app, cmd_slice, &out_sb, &quit, st->now_sec, 0, 0, 0);
    if (quit) st->quit_requested = 1;
    if (!ok) {
        Str resp = str_make(out_sb.buf, out_sb.len);
        isize eol = 0;
        while (eol < resp.len && resp.data[eol] != '\n') eol++;
        ns_fail(st, "agent error: %.*s", (i32)isize_min(eol, NS_ERR_SNIP_MAX * NS_ARG_TWO), resp.cdata);
    }
    os_mem_free(out_mem);
    return ok;
}

static b32 ns_dispatch_cmd(NoteScriptState *st, NoteApp *app, Arena *a, Str cmd_slice,
                           const Str *argv, i32 argc) {
    Str cmd = argv[0];
    if (agent_is(cmd, "VIEWPORT")) {
        i64 w = 0;
        i64 h = 0;
        if (argc < NS_ARG_THREE || !str_parse_i64(argv[1], &w) || !str_parse_i64(argv[NS_ARG_TWO], &h) ||
            w < NS_MIN_W || w > NS_MAX_W || h < NS_MIN_H || h > NS_MAX_H) {
            return ns_fail(st, "VIEWPORT requires <w 320..3840> <h 240..2160> [zoom] [dpi]");
        }
        f32 zoom = (app->zoom > 0.0f) ? app->zoom : NS_DEF_SCALE;
        f32 dpi = (app->dpi_scale > 0.0f) ? app->dpi_scale : NS_DEF_SCALE;
        if (argc >= NS_ARG_FOUR && !str_parse_f32(argv[NS_ARG_THREE], &zoom)) {
            return ns_fail(st, "VIEWPORT invalid zoom");
        }
        if (argc >= NS_ARG_FIVE && !str_parse_f32(argv[NS_ARG_FOUR], &dpi)) {
            return ns_fail(st, "VIEWPORT invalid dpi");
        }
        zoom = f32_clamp(NS_MIN_SCALE, zoom, NS_MAX_SCALE);
        dpi = f32_clamp(NS_MIN_SCALE, dpi, NS_MAX_SCALE);
        if (st->host.resize_viewport && !st->host.resize_viewport(st->host.ctx, (i32)w, (i32)h, zoom, dpi)) {
            return ns_fail(st, "VIEWPORT host resize failed (%lldx%lld)", (i64)w, (i64)h);
        }
        app->zoom = zoom;
        app->dpi_scale = dpi;
        st->inp.win_w = (i32)w;
        st->inp.win_h = (i32)h;
        app->fast_paint.valid = 0;
        ns_step_one(st, app, NS_DEF_DT_SEC);
        return 1;
    }
    if (agent_is(cmd, "RESET")) return ns_exec_reset(st, app);
    if (agent_is(cmd, "STEP")) {
        i64 frames = 1;
        i64 dt_ms = NS_DEF_DT_MS;
        if (argc >= NS_ARG_TWO && (!str_parse_i64(argv[1], &frames) || frames < 1 || frames > NS_MAX_STEP_FRAMES)) {
            return ns_fail(st, "STEP invalid frame count");
        }
        if (argc >= NS_ARG_THREE && (!str_parse_i64(argv[NS_ARG_TWO], &dt_ms) || dt_ms < 0)) {
            return ns_fail(st, "STEP invalid dt_ms");
        }
        f64 dt = (f64)dt_ms * NS_MS_TO_SEC;
        for (i64 f = 0; f < frames; ++f) ns_step_one(st, app, dt);
        return 1;
    }
    if (agent_is(cmd, "MOVE")) {
        i64 x = 0;
        i64 y = 0;
        if (argc < NS_ARG_THREE || !str_parse_i64(argv[1], &x) || !str_parse_i64(argv[NS_ARG_TWO], &y)) {
            return ns_fail(st, "MOVE requires <x> <y>");
        }
        st->inp.mouse_x = (i32)x;
        st->inp.mouse_y = (i32)y;
        ns_step_one(st, app, NS_DEF_DT_SEC);
        return 1;
    }
    if (agent_is(cmd, "CLICK") || agent_is(cmd, "DBLCLICK")) {
        b32 is_dbl = agent_is(cmd, "DBLCLICK");
        i64 x = 0;
        i64 y = 0;
        if (argc < NS_ARG_THREE || !str_parse_i64(argv[1], &x) || !str_parse_i64(argv[NS_ARG_TWO], &y)) {
            return ns_fail(st, "%s requires <x> <y>", is_dbl ? "DBLCLICK" : "CLICK");
        }
        OS_MouseBtn btn = OS_MBTN_LEFT;
        if (!is_dbl && argc >= NS_ARG_FOUR && !ns_parse_mbtn(argv[NS_ARG_THREE], &btn)) {
            return ns_fail(st, "CLICK invalid button '%.*s'", (i32)argv[NS_ARG_THREE].len, argv[NS_ARG_THREE].cdata);
        }
        ns_click_at(st, app, (i32)x, (i32)y, btn);
        if (is_dbl) ns_click_at(st, app, (i32)x, (i32)y, OS_MBTN_LEFT);
        return 1;
    }
    if (agent_is(cmd, "DRAG")) {
        i64 xy[NS_ARG_FOUR];
        if (argc < NS_ARG_FIVE) return ns_fail(st, "DRAG requires <x0> <y0> <x1> <y1> [steps] [btn]");
        for (i32 i = 0; i < NS_ARG_FOUR; ++i) {
            if (!str_parse_i64(argv[1 + i], &xy[i])) return ns_fail(st, "DRAG invalid coordinate");
        }
        i64 steps = NS_DEF_DRAG_STEPS;
        OS_MouseBtn btn = OS_MBTN_LEFT;
        if (argc >= NS_ARG_SIX) {
            if (!str_parse_i64(argv[NS_ARG_FIVE], &steps) || steps < 1 || steps > NS_MAX_DRAG_STEPS) {
                return ns_fail(st, "DRAG invalid steps");
            }
        }
        if (argc >= NS_ARG_SEVEN && !ns_parse_mbtn(argv[NS_ARG_SIX], &btn)) {
            return ns_fail(st, "DRAG invalid button");
        }
        st->inp.mouse_x = (i32)xy[0];
        st->inp.mouse_y = (i32)xy[1];
        st->inp.btn_down[btn] = 1;
        st->inp.btn_pressed[btn] = 1;
        ns_step_one(st, app, NS_DEF_DT_SEC);
        for (i64 i = 1; i <= steps; ++i) {
            st->inp.mouse_x = (i32)(xy[0] + ((xy[NS_ARG_TWO] - xy[0]) * i) / steps);
            st->inp.mouse_y = (i32)(xy[1] + ((xy[NS_ARG_THREE] - xy[1]) * i) / steps);
            st->inp.btn_down[btn] = 1;
            ns_step_one(st, app, NS_DEF_DT_SEC);
        }
        st->inp.btn_down[btn] = 0;
        st->inp.btn_released[btn] = 1;
        ns_step_one(st, app, NS_DEF_DT_SEC);
        return 1;
    }
    if (agent_is(cmd, "SCROLL")) {
        f32 dx = 0.0f;
        f32 dy = 0.0f;
        if (argc < NS_ARG_THREE || !str_parse_f32(argv[1], &dx) || !str_parse_f32(argv[NS_ARG_TWO], &dy)) {
            return ns_fail(st, "SCROLL requires <dx> <dy>");
        }
        st->inp.scroll_x = dx;
        st->inp.scroll_y = dy;
        ns_step_one(st, app, NS_DEF_DT_SEC);
        return 1;
    }
    if (agent_is(cmd, "KEY")) {
        if (argc < NS_ARG_TWO) return ns_fail(st, "KEY requires <key|ctrl+shift+alt+key>");
        OS_Key k = OS_KEY_NONE;
        u32 mods = 0;
        if (!ns_parse_key_combo(argv[1], &k, &mods)) {
            return ns_fail(st, "KEY unknown key '%.*s'", (i32)argv[1].len, argv[1].cdata);
        }
        st->inp.keys[0].key = k;
        st->inp.keys[0].mods = mods;
        st->inp.key_count = 1;
        st->inp.mods = mods;
        ns_step_one(st, app, NS_DEF_DT_SEC);
        st->inp.mods = 0;
        return 1;
    }
    if (agent_is(cmd, "TYPE")) {
        if (argc < NS_ARG_TWO) return ns_fail(st, "TYPE requires <text>");
        return ns_exec_type(st, app, argv[1]);
    }
    if (agent_is(cmd, "CLICK_WIDGET") || agent_is(cmd, "HOVER_WIDGET")) {
        b32 is_click = agent_is(cmd, "CLICK_WIDGET");
        if (argc < NS_ARG_TWO || argv[1].len <= 0) {
            return ns_fail(st, "%s requires <label>", is_click ? "CLICK_WIDGET" : "HOVER_WIDGET");
        }
        if (!st->host.find_widget) return ns_fail(st, "%s requires host find_widget hook", is_click ? "CLICK_WIDGET" : "HOVER_WIDGET");
        Rect r = {0};
        if (!st->host.find_widget(st->host.ctx, argv[1], &r)) {
            return ns_fail(st, "widget not found: '%.*s'", (i32)argv[1].len, argv[1].cdata);
        }
        i32 cx = r.x + r.w / NS_ARG_TWO;
        i32 cy = r.y + r.h / NS_ARG_TWO;
        if (is_click) {
            OS_MouseBtn btn = OS_MBTN_LEFT;
            if (argc >= NS_ARG_THREE && !ns_parse_mbtn(argv[NS_ARG_TWO], &btn)) {
                return ns_fail(st, "CLICK_WIDGET invalid button");
            }
            ns_click_at(st, app, cx, cy, btn);
        } else {
            st->inp.mouse_x = cx;
            st->inp.mouse_y = cy;
            ns_step_one(st, app, NS_DEF_DT_SEC);
        }
        return 1;
    }
    if (agent_is(cmd, "EXPECT_STATE")) return ns_exec_expect_state(st, app, argv, argc);
    if (agent_is(cmd, "EXPECT_TEXT")) return ns_exec_expect_text_or_line(st, app, a, argv, argc, 0);
    if (agent_is(cmd, "EXPECT_LINE")) return ns_exec_expect_text_or_line(st, app, a, argv, argc, 1);
    if (agent_is(cmd, "EXPECT_SEL")) {
        i64 lo = 0;
        i64 hi = 0;
        if (argc < NS_ARG_THREE || !str_parse_i64(argv[1], &lo) || !str_parse_i64(argv[NS_ARG_TWO], &hi)) {
            return ns_fail(st, "EXPECT_SEL requires <lo> <hi>");
        }
        NoteTab *tab = note_app_active_tab(app);
        if (!tab) return ns_fail(st, "EXPECT_SEL no active tab");
        i64 alo = tab->doc.cursor;
        i64 ahi = tab->doc.cursor;
        (void)doc_sel_range(&tab->doc, &alo, &ahi);
        if (alo != lo || ahi != hi) {
            return ns_fail(st, "EXPECT_SEL got %lld..%lld want %lld..%lld",
                           (i64)alo, (i64)ahi, (i64)lo, (i64)hi);
        }
        return 1;
    }
    if (agent_is(cmd, "EXPECT_WIDGET") || agent_is(cmd, "EXPECT_NO_WIDGET")) {
        b32 want = agent_is(cmd, "EXPECT_WIDGET");
        if (argc < NS_ARG_TWO || argv[1].len <= 0) {
            return ns_fail(st, "%s requires <label>", want ? "EXPECT_WIDGET" : "EXPECT_NO_WIDGET");
        }
        if (!st->host.find_widget) return ns_fail(st, "find_widget hook not available");
        Rect r = {0};
        b32 found = st->host.find_widget(st->host.ctx, argv[1], &r);
        if (found != want) {
            return ns_fail(st, "%s '%.*s' failed (found=%d)",
                           want ? "EXPECT_WIDGET" : "EXPECT_NO_WIDGET",
                           (i32)argv[1].len, argv[1].cdata, found ? 1 : 0);
        }
        return 1;
    }
    if (agent_is(cmd, "SNAP")) return ns_exec_snap(st, app, a, argv, argc);
    if (agent_is(cmd, "END")) {
        st->done = 1;
        return 1;
    }
    return ns_exec_agent_fallback(st, app, cmd_slice);
}

/* ---- Public Lifecycle & Execution API ---- */

static void note_script_load_mem(NoteScriptState *st, const char *name, Str content,
                                 const NoteScriptHost *host) {
    if (!st) return;
    mem_zero(st, sizeof(*st));
    cstr_copy_cstr(st->path, (isize)sizeof(st->path), (name && name[0]) ? name : "<memory>");
    st->src = (u8 *)content.data;
    st->src_len = content.len;
    st->owns_src = 0;
    st->line_no = 1;
    st->now_sec = os_now_sec();
    if (host) st->host = *host;
    ns_reset_input(st);
}

static b32 note_script_load(NoteScriptState *st, const char *path, const NoteScriptHost *host) {
    if (!st) return 0;
    mem_zero(st, sizeof(*st));
    cstr_copy_cstr(st->path, (isize)sizeof(st->path), (path && path[0]) ? path : "<null>");
    st->line_no = 1;
    st->now_sec = os_now_sec();
    if (host) st->host = *host;
    ns_reset_input(st);
    if (!path || !path[0]) return ns_fail(st, "empty script path");

    u8 *data = 0;
    isize len = 0;
    if (!os_fs_read_file(path, NS_MAX_FILE_BYTES, &data, &len)) {
        return ns_fail(st, "failed to read script file");
    }
    st->src = data;
    st->src_len = len;
    st->owns_src = 1;
    return 1;
}

static void note_script_free(NoteScriptState *st) {
    if (!st) return;
    if (st->owns_src && st->src) os_mem_free(st->src);
    mem_zero(st, sizeof(*st));
}

static b32 note_script_step_next(NoteScriptState *st, NoteApp *app) {
    if (!st || !app || st->done || st->failed) return 0;
    Str cmd_slice = STR_EMPTY;
    i32 cmd_line = st->line_no;
    b32 unterm = 0;
    if (!ns_next_cmd(st, &cmd_slice, &cmd_line, &unterm)) {
        st->done = 1;
        return 0;
    }
    st->cmd_line = cmd_line;
    if (unterm) return ns_fail(st, "unterminated quote or raw literal");

    ArenaTemp scratch = scratch_begin(0, 0);
    Str *argv = arena_push(scratch.arena, Str, NOTE_AGENT_MAX_ARGS);
    i32 argc = 0;
    b32 ok = 1;
    if (!agent_tokenize_cmd(scratch.arena, cmd_slice, argv, NOTE_AGENT_MAX_ARGS, &argc)) {
        ok = ns_fail(st, "failed to tokenize command");
    } else if (argc > 0) {
        ok = ns_dispatch_cmd(st, app, scratch.arena, cmd_slice, argv, argc);
    }
    scratch_end(scratch);
    if (!ok) return 0;
    st->cmds_run++;
    if (st->quit_requested) st->done = 1;
    return st->done ? 0 : 1;
}

static b32 note_script_run_all(NoteScriptState *st, NoteApp *app) {
    if (!st || !app) return 0;
    while (!st->done && !st->failed) {
        (void)note_script_step_next(st, app);
    }
    return !st->failed ? 1 : 0;
}
