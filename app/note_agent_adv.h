#pragma once

/*
 * app/note_agent_adv.h — Progressive HELP, Synthetic Input, Diff Checkpoints,
 * Numbered Line Reads & Atomic Multi-Span PATCH (Pure C11).
 *
 * Included by app/note_agent.h after app/note_agent_ext.h.
 * Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NOTE_DIFF_RING_CAP    = 8,
    NOTE_DIFF_MAX_BYTES   = 2 * 1024 * 1024,
    NOTE_DIFF_OUT_CAP     = 512 * 1024,
    NOTE_DIFF_GROW        = 2,
    NOTE_PATCH_MAX_SPANS  = 256,
    NOTE_PATCH_INIT_CAP   = 16,
    NOTE_LINES_OUT_CAP    = 1024 * 1024,
    NOTE_LINES_PAD        = 32,
};

typedef struct {
    u64   gen;
    u8   *data;
    isize len;
    i64   lines;
} NoteDiffSnap;

typedef struct {
    void        (*destroy)(void *self);
    i32           count;
    i32           head;
    NoteDiffSnap  snaps[NOTE_DIFF_RING_CAP];
} NoteDiffRing;

typedef struct {
    i64   off0;
    i64   off1;
    u8   *text;
    isize len;
} AgentPatchSpan;

struct AgentPatchBuf {
    b32             active;
    b32             failed;
    i32             tab_idx;
    u64             start_gen;
    AgentPatchSpan *spans;
    i32             count;
    i32             cap;
};

static void agent_patch_free(AgentPatchBuf *p) {
    if (!p) return;
    if (p->spans) {
        for (i32 i = 0; i < p->count; ++i) {
            if (p->spans[i].text) os_mem_free(p->spans[i].text);
        }
        os_mem_free(p->spans);
    }
    mem_zero(p, sizeof(*p));
}

static void agent_diff_ring_destroy(void *raw) {
    NoteDiffRing *r = (NoteDiffRing *)raw;
    if (!r) return;
    for (i32 i = 0; i < NOTE_DIFF_RING_CAP; ++i) {
        if (r->snaps[i].data) os_mem_free(r->snaps[i].data);
    }
    os_mem_free(r);
}

/* ---- Progressive HELP [topic] (backed by unified kAgentCmds[]) ---- */

static i32 agent_cmd_help(AgentCtx *c, NoteTab *tab) {
    (void)tab;
    static const char *const kCats[] = {
        "files", "read", "edit", "overlays", "input", "diff", "checkpoint", "settings", "plugins"
    };
    if (c->argc < 2) {
        sb_cstr(c->out,
                "NoteDesk Agent Protocol — Progressive Help\n"
                "Categories: files, read, edit, overlays, input, diff, checkpoint, settings, plugins\n"
                "Tip: HELP <category> for commands, HELP <command> for details.\n"
                "Framing: ';' or '\\n' separated, END-terminated; raw binary literal: @<N>\\n<N bytes>.\n"
                "Raw strings: use '...' ('' -> ') or r\"...\" (or @<N>) for Windows paths to avoid \\n/\\t escapes.\n"
                "Tab scoping: prefix 'WITH_TAB <idx> <cmd...>' or pass 'tab=<idx>' without stealing focus.\n"
                "OK HELP\n");
        return 1;
    }
    Str topic = c->argv[1];
    if (agent_cmd_help_plugins(c, topic)) return 1;
    isize ncmds = 0;
    const AgentCmdSpec *tbl = agent_cmd_table(&ncmds);
    for (isize ci = 0; ci < countof(kCats); ++ci) {
        if (!agent_is(topic, kCats[ci])) continue;
        sb_fmt(c->out, "Category: %s\n", kCats[ci]);
        for (isize i = 0; i < ncmds; ++i) {
            if (cstr_eq(tbl[i].cat, kCats[ci])) {
                sb_fmt(c->out, "  %-18s %s\n", tbl[i].name, tbl[i].syntax);
            }
        }
        sb_fmt(c->out, "OK HELP topic=%s\n", kCats[ci]);
        return 1;
    }
    const AgentCmdSpec *sp = agent_find_cmd_spec(topic);
    if (sp) {
        sb_fmt(c->out, "Command: %s [%s]\n  Syntax:  %s\n  Desc:    %s\n  Example: %s\n  Returns: %s\nOK HELP topic=%s\n",
               sp->name, sp->cat, sp->syntax, sp->desc, sp->example, sp->ret, sp->name);
        return 1;
    }
    return agent_err(c->out, "HELP", "unknown topic; try HELP for categories");
}

/* ---- Synthetic Input Injection (INPUT_*) ---- */

static b32 agent_parse_mod_token(Str tok, u32 *io_mods) {
    tok = str_trim(tok);
    if (tok.len <= 0 || agent_is(tok, "none") || agent_is(tok, "0")) return 1;
    if (agent_is(tok, "ctrl") || agent_is(tok, "control")) {
        *io_mods |= OS_MOD_CTRL;
        return 1;
    }
    if (agent_is(tok, "shift")) {
        *io_mods |= OS_MOD_SHIFT;
        return 1;
    }
    if (agent_is(tok, "alt") || agent_is(tok, "meta")) {
        *io_mods |= OS_MOD_ALT;
        return 1;
    }
    return 0;
}

static b32 agent_parse_mods(Str s, u32 *out_mods) {
    u32 mods = 0;
    isize pos = 0;
    while (pos < s.len) {
        isize start = pos;
        while (pos < s.len && s.data[pos] != '+' && s.data[pos] != ',' && s.data[pos] != '|') pos++;
        if (!agent_parse_mod_token(str_slice(s, start, pos), &mods)) return 0;
        if (pos < s.len) pos++;
    }
    *out_mods = mods;
    return 1;
}

static OS_Key agent_parse_key_name(Str s) {
    static const AgentEnumMap kKeyNames[] = {
        { "enter", OS_KEY_RETURN }, { "return", OS_KEY_RETURN },
        { "escape", OS_KEY_ESCAPE }, { "esc", OS_KEY_ESCAPE },
        { "tab", OS_KEY_TAB }, { "space", OS_KEY_SPACE }, { "backspace", OS_KEY_BACKSPACE }, { "bs", OS_KEY_BACKSPACE },
        { "delete", OS_KEY_DELETE }, { "del", OS_KEY_DELETE },
        { "left", OS_KEY_LEFT }, { "right", OS_KEY_RIGHT },
        { "up", OS_KEY_UP }, { "down", OS_KEY_DOWN },
        { "home", OS_KEY_HOME }, { "end", OS_KEY_END },
        { "pageup", OS_KEY_PAGE_UP }, { "pgup", OS_KEY_PAGE_UP }, { "page_up", OS_KEY_PAGE_UP },
        { "pagedown", OS_KEY_PAGE_DOWN }, { "pgdn", OS_KEY_PAGE_DOWN }, { "page_down", OS_KEY_PAGE_DOWN },
        { "f1", OS_KEY_F1 }, { "f3", OS_KEY_F3 }, { "f5", OS_KEY_F5 }, { "f7", OS_KEY_F7 }, { "f11", OS_KEY_F11 },
        { "plus", OS_KEY_PLUS }, { "+", OS_KEY_PLUS }, { "=", OS_KEY_PLUS },
        { "minus", OS_KEY_MINUS }, { "-", OS_KEY_MINUS },
        { "0", OS_KEY_ZERO }, { "zero", OS_KEY_ZERO },
        { "slash", OS_KEY_SLASH }, { "/", OS_KEY_SLASH },
        { "lbracket", OS_KEY_LBRACKET }, { "[", OS_KEY_LBRACKET },
        { "rbracket", OS_KEY_RBRACKET }, { "]", OS_KEY_RBRACKET },
    };
    s = str_trim(s);
    if (s.len == 1) {
        u8 ch = ascii_lower(s.data[0]);
        if (ch >= 'a' && ch <= 'z') return (OS_Key)(OS_KEY_A + (u32)(ch - 'a'));
        if (ch >= '1' && ch <= '9') return (OS_Key)(OS_KEY_1 + (u32)(ch - '1'));
    }
    for (isize i = 0; i < countof(kKeyNames); ++i) {
        if (agent_is(s, kKeyNames[i].name)) return (OS_Key)kKeyNames[i].val;
    }
    return OS_KEY_NONE;
}

static b32 agent_synth_has_btn(const OS_Input *s) {
    for (i32 b = 0; b < OS_MBTN_COUNT; ++b) {
        if (s->btn_pressed[b]) return 1;
    }
    return 0;
}

static b32 agent_synth_is_busy(const OS_Input *s) {
    return (s->key_count > 0 || s->text_len > 0 || agent_synth_has_btn(s)) ? 1 : 0;
}

static OS_Input *agent_synth_push_slot(NoteApp *app, b32 need_queue, b32 *out_queued) {
    if (out_queued) *out_queued = 0;
    const NoteAppV3State *v3c = note_app_v3_get(app);
    b32 use_q = (need_queue || (v3c && v3c->synth_q_count > 0)) ? 1 : 0;
    if (!use_q) return &app->synth_inp;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (!v3 || v3->synth_q_count >= NOTE_SYNTH_Q_CAP) return 0;
    i32 tail = (v3->synth_q_head + v3->synth_q_count) % NOTE_SYNTH_Q_CAP;
    OS_Input *slot = &v3->synth_q[tail];
    mem_zero(slot, sizeof(*slot));
    v3->synth_q_count++;
    if (out_queued) *out_queued = 1;
    return slot;
}

static void agent_synth_set_mouse(NoteApp *app, i32 x, i32 y) {
    if (!agent_synth_has_btn(&app->synth_inp)) {
        app->synth_inp.mouse_x = x;
        app->synth_inp.mouse_y = y;
        app->synth_inp.mouse_in_window = 1;
    }
    app->has_synth_mouse = 1;
    app->synth_mouse_x = x;
    app->synth_mouse_y = y;
    app->has_synth_inp = 1;
    app->immediate_redraw = 1;
}

static i32 agent_cmd_input(AgentCtx *c, NoteTab *tab) {
    (void)tab;
    Str cmd = c->argv[0];
    NoteApp *app = c->app;
    if (agent_is(cmd, "INPUT_CLICK")) {
        i64 xy[2];
        if (!agent_parse_i64_n(c, 1, 2, xy)) {
            return agent_err(c->out, "INPUT_CLICK", "invalid coordinates");
        }
        static const AgentEnumMap kBtns[] = {
            { "left", OS_MBTN_LEFT }, { "middle", OS_MBTN_MIDDLE }, { "right", OS_MBTN_RIGHT },
        };
        static const char *const kBtnNames[] = {
            [OS_MBTN_LEFT] = "left", [OS_MBTN_MIDDLE] = "middle", [OS_MBTN_RIGHT] = "right",
        };
        u32 btn = (u32)OS_MBTN_LEFT;
        if (c->argc >= NOTE_AGENT_ARG_FOUR &&
            !agent_parse_enum(c->argv[NOTE_AGENT_ARG_THREE], kBtns, countof(kBtns), 0, &btn)) {
            return agent_err(c->out, "INPUT_CLICK", "invalid button");
        }
        u32 mods = 0;
        if (c->argc >= NOTE_AGENT_ARG_FIVE && !agent_parse_mods(c->argv[NOTE_AGENT_ARG_FOUR], &mods)) {
            return agent_err(c->out, "INPUT_CLICK", "invalid modifiers");
        }
        b32 need_q = (app->synth_click_release_pending ||
                      (app->has_synth_inp && agent_synth_is_busy(&app->synth_inp))) ? 1 : 0;
        b32 queued = 0;
        OS_Input *dst = agent_synth_push_slot(app, need_q, &queued);
        if (!dst) return agent_err(c->out, "INPUT_CLICK", "input queue full");
        dst->mouse_x = (i32)xy[0];
        dst->mouse_y = (i32)xy[1];
        dst->mouse_in_window = 1;
        dst->focused = 1;
        dst->mods |= mods;
        dst->btn_pressed[btn] = 1;
        dst->btn_down[btn] = 1;
        if (!queued) {
            app->has_synth_mouse = 1;
            app->synth_mouse_x = (i32)xy[0];
            app->synth_mouse_y = (i32)xy[1];
            app->has_synth_inp = 1;
            app->synth_click_release_pending = 1;
            app->synth_click_btn = (i32)btn;
            app->synth_click_x = (i32)xy[0];
            app->synth_click_y = (i32)xy[1];
        }
        app->immediate_redraw = 1;
        app->fast_paint.valid = 0;
        if (mods != 0) {
            sb_fmt(c->out, "OK INPUT_CLICK x=%d y=%d btn=%s mods=%u\n", (i32)xy[0], (i32)xy[1], kBtnNames[btn], mods);
        } else {
            sb_fmt(c->out, "OK INPUT_CLICK x=%d y=%d btn=%s\n", (i32)xy[0], (i32)xy[1], kBtnNames[btn]);
        }
        return 1;
    }
    if (agent_is(cmd, "INPUT_MOVE")) {
        i64 xy[2];
        if (!agent_parse_i64_n(c, 1, 2, xy)) {
            return agent_err(c->out, "INPUT_MOVE", "invalid coordinates");
        }
        agent_synth_set_mouse(app, (i32)xy[0], (i32)xy[1]);
        sb_fmt(c->out, "OK INPUT_MOVE x=%d y=%d\n", (i32)xy[0], (i32)xy[1]);
        return 1;
    }
    if (agent_is(cmd, "INPUT_SCROLL")) {
        f32 dx = 0.0f;
        f32 dy = 0.0f;
        if (c->argc < NOTE_AGENT_ARG_THREE || !str_parse_f32(c->argv[1], &dx) ||
            !str_parse_f32(c->argv[2], &dy)) {
            return agent_err(c->out, "INPUT_SCROLL", "invalid delta");
        }
        b32 need_q = (app->has_synth_inp &&
                      (agent_synth_has_btn(&app->synth_inp) ||
                       f32_abs(app->synth_inp.scroll_x) > OS_SCROLL_EPS ||
                       f32_abs(app->synth_inp.scroll_y) > OS_SCROLL_EPS)) ? 1 : 0;
        b32 queued = 0;
        OS_Input *dst = agent_synth_push_slot(app, need_q, &queued);
        if (!dst) return agent_err(c->out, "INPUT_SCROLL", "input queue full");
        dst->scroll_x += dx;
        dst->scroll_y += dy;
        if (!queued) app->has_synth_inp = 1;
        app->immediate_redraw = 1;
        app->fast_paint.valid = 0;
        sb_fmt(c->out, "OK INPUT_SCROLL dx=%.2f dy=%.2f\n", (f64)dx, (f64)dy);
        return 1;
    }
    if (agent_is(cmd, "INPUT_KEY")) {
        if (c->argc < 2) return agent_err(c->out, "INPUT_KEY", "missing key");
        u32 mods = 0;
        Str key_tok = c->argv[1];
        if (c->argc >= NOTE_AGENT_ARG_THREE) {
            if (!agent_parse_mods(c->argv[2], &mods)) {
                return agent_err(c->out, "INPUT_KEY", "invalid modifiers");
            }
        } else if (key_tok.len > 1 && str_find(key_tok, STR("+")) >= 0) {
            isize last_p = IDX_NONE;
            for (isize i = 0; i < key_tok.len; ++i) {
                if (key_tok.data[i] == '+') last_p = i;
            }
            if (last_p > 0 && last_p + 1 < key_tok.len) {
                if (!agent_parse_mods(str_slice(key_tok, 0, last_p), &mods)) {
                    return agent_err(c->out, "INPUT_KEY", "invalid modifiers");
                }
                key_tok = str_slice(key_tok, last_p + 1, key_tok.len);
            }
        }
        OS_Key key = agent_parse_key_name(key_tok);
        if (key == OS_KEY_NONE) return agent_err(c->out, "INPUT_KEY", "unknown key");
        b32 need_q = (app->synth_click_release_pending ||
                      (app->has_synth_inp && agent_synth_is_busy(&app->synth_inp))) ? 1 : 0;
        b32 queued = 0;
        OS_Input *dst = agent_synth_push_slot(app, need_q, &queued);
        if (!dst || dst->key_count >= OS_INPUT_KEY_CAP) {
            return agent_err(c->out, "INPUT_KEY", "key queue full");
        }
        dst->keys[dst->key_count].key = key;
        dst->keys[dst->key_count].mods = mods;
        dst->key_count++;
        dst->mods |= mods;
        dst->focused = 1;
        if (!queued) app->has_synth_inp = 1;
        app->immediate_redraw = 1;
        app->fast_paint.valid = 0;
        sb_fmt(c->out, "OK INPUT_KEY key=%u mods=%u\n", (u32)key, mods);
        return 1;
    }
    if (agent_is(cmd, "INPUT_TEXT")) {
        if (c->argc < 2) return agent_err(c->out, "INPUT_TEXT", "missing text");
        Str payload = c->argv[1];
        b32 need_q = (app->synth_click_release_pending ||
                      (app->has_synth_inp && agent_synth_is_busy(&app->synth_inp))) ? 1 : 0;
        b32 queued = 0;
        OS_Input *dst = agent_synth_push_slot(app, need_q, &queued);
        if (!dst) return agent_err(c->out, "INPUT_TEXT", "input queue full");
        isize avail = (isize)OS_INPUT_TEXT_CAP - dst->text_len;
        isize take = isize_clamp(0, payload.len, avail);
        if (take > 0) {
            mem_copy(dst->text_utf8 + dst->text_len, payload.data, (usize)take);
            dst->text_len += take;
        }
        dst->focused = 1;
        if (!queued) app->has_synth_inp = 1;
        app->immediate_redraw = 1;
        app->fast_paint.valid = 0;
        sb_fmt(c->out, "OK INPUT_TEXT bytes=%lld\n", (i64)take);
        return 1;
    }
    return NOTE_AGENT_UNHANDLED;
}

/* ---- Checkpoints (MARK), Line Diff (GET_DIFF via note_diff.c) & Numbered Lines (GET_LINES) ---- */

static i32 agent_cmd_diff_lines(AgentCtx *c, NoteTab *tab) {
    Str cmd = c->argv[0];
    if (agent_is(cmd, "MARK")) {
        if (!tab) return agent_err(c->out, "MARK", "no active tab");
        if (tab->doc.total_bytes > (i64)NOTE_DIFF_MAX_BYTES) {
            return agent_err(c->out, "MARK", "document exceeds 2 MiB checkpoint limit");
        }
        NoteDiffRing *ring = (NoteDiffRing *)tab->diff_snaps;
        if (!ring) {
            ring = (NoteDiffRing *)os_mem_calloc(1, sizeof(NoteDiffRing));
            if (!ring) return agent_err(c->out, "MARK", "out of memory");
            ring->destroy = agent_diff_ring_destroy;
            tab->diff_snaps = ring;
        }
        isize blen = (isize)tab->doc.total_bytes;
        u8 *buf = 0;
        if (blen > 0) {
            buf = (u8 *)os_mem_alloc((usize)blen);
            if (!buf) return agent_err(c->out, "MARK", "out of memory");
            (void)doc_read_bytes(&tab->doc, 0, buf, (i64)blen);
        }
        i32 slot = ring->head;
        ring->head = (ring->head + 1) % NOTE_DIFF_RING_CAP;
        if (ring->count < NOTE_DIFF_RING_CAP) ring->count++;
        if (ring->snaps[slot].data) os_mem_free(ring->snaps[slot].data);
        ring->snaps[slot].gen = tab->doc.edit_gen;
        ring->snaps[slot].data = buf;
        ring->snaps[slot].len = blen;
        ring->snaps[slot].lines = doc_total_lines(&tab->doc);
        sb_fmt(c->out, "OK MARK gen=%llu lines=%lld bytes=%lld\n",
               (u64)tab->doc.edit_gen, (i64)ring->snaps[slot].lines, (i64)blen);
        return 1;
    }
    if (agent_is(cmd, "GET_DIFF")) {
        if (!tab) return agent_err(c->out, "GET_DIFF", "no active tab");
        i64 want_gen = IDX_NONE;
        if (c->argc >= 2) {
            if (!str_parse_i64(c->argv[1], &want_gen) || want_gen < 0) {
                return agent_err(c->out, "GET_DIFF", "invalid generation");
            }
            if ((u64)want_gen == tab->doc.edit_gen) {
                sb_fmt(c->out, "OK DIFF from_gen=%llu to_gen=%llu changes=0\n",
                       (u64)want_gen, (u64)tab->doc.edit_gen);
                return 1;
            }
        }
        NoteDiffRing *ring = (NoteDiffRing *)tab->diff_snaps;
        if (!ring || ring->count <= 0) {
            return agent_err(c->out, "GET_DIFF", "no checkpoint; call MARK first");
        }
        const NoteDiffSnap *snap = 0;
        if (want_gen >= 0) {
            for (i32 k = 0; k < ring->count; ++k) {
                i32 idx = (ring->head - 1 - k + NOTE_DIFF_RING_CAP * NOTE_DIFF_GROW) % NOTE_DIFF_RING_CAP;
                if (ring->snaps[idx].gen == (u64)want_gen) {
                    snap = &ring->snaps[idx];
                    break;
                }
            }
            if (!snap) return agent_err(c->out, "GET_DIFF", "checkpoint gen not found");
        } else {
            snap = &ring->snaps[(ring->head - 1 + NOTE_DIFF_RING_CAP) % NOTE_DIFF_RING_CAP];
        }
        if (tab->doc.total_bytes > (i64)NOTE_DIFF_MAX_BYTES) {
            return agent_err(c->out, "GET_DIFF", "document exceeds 2 MiB diff limit");
        }
        isize clen = (isize)tab->doc.total_bytes;
        u8 *cbuf = (clen > 0) ? (u8 *)os_mem_alloc((usize)clen) : 0;
        if (clen > 0 && !cbuf) return agent_err(c->out, "GET_DIFF", "out of memory");
        if (clen > 0) (void)doc_read_bytes(&tab->doc, 0, cbuf, (i64)clen);
        if (clen == snap->len && (clen == 0 || mem_eq(cbuf, snap->data, (usize)clen))) {
            os_mem_free(cbuf);
            sb_fmt(c->out, "OK DIFF from_gen=%llu to_gen=%llu changes=0\n",
                   (u64)snap->gen, (u64)tab->doc.edit_gen);
            return 1;
        }
        NoteDiffView *dv = arena_push(c->a, NoteDiffView, 1);
        char *diff_mem = (char *)os_mem_alloc((usize)NOTE_DIFF_OUT_CAP);
        if (!dv || !diff_mem) {
            os_mem_free(diff_mem);
            os_mem_free(cbuf);
            return agent_err(c->out, "GET_DIFF", "out of memory");
        }
        dv->left.buf = snap->data;
        dv->left.len = snap->len;
        dv->right.buf = cbuf;
        dv->right.len = clen;
        b32 ok_diff = note_diff_compute_buffers(dv);
        StrBuf db = sb_from_buf(diff_mem, NOTE_DIFF_OUT_CAP);
        i32 changes = 0;
        if (ok_diff) {
            for (i32 hi = 0; hi < dv->hunk_count; ++hi) {
                const NoteDiffHunk *h = &dv->hunks[hi];
                for (i32 k = 0; k < h->left_count; ++k) {
                    Str ln = note_diff_side_line(&dv->left, h->left_start + k);
                    sb_fmt(&db, "-%d: %.*s\n", h->left_start + k + 1, (i32)ln.len, ln.cdata);
                    changes++;
                }
                for (i32 k = 0; k < h->right_count; ++k) {
                    Str ln = note_diff_side_line(&dv->right, h->right_start + k);
                    sb_fmt(&db, "+%d: %.*s\n", h->right_start + k + 1, (i32)ln.len, ln.cdata);
                    changes++;
                }
            }
        }
        os_mem_free(dv->left.line_offs);
        os_mem_free(dv->left.line_lens);
        os_mem_free(dv->left.line_hashes);
        os_mem_free(dv->right.line_offs);
        os_mem_free(dv->right.line_lens);
        os_mem_free(dv->right.line_hashes);
        os_mem_free(dv->rows);
        os_mem_free(dv->hunks);
        os_mem_free(dv->vis);
        os_mem_free(dv->fold_expanded);
        if (!ok_diff) {
            os_mem_free(diff_mem);
            os_mem_free(cbuf);
            return agent_err(c->out, "GET_DIFF", "out of memory");
        }
        sb_fmt(c->out, "OK DIFF from_gen=%llu to_gen=%llu changes=%d\n",
               (u64)snap->gen, (u64)tab->doc.edit_gen, changes);
        if (db.len > 0) sb_str(c->out, str_make(db.buf, db.len));
        os_mem_free(diff_mem);
        os_mem_free(cbuf);
        return 1;
    }
    if (agent_is(cmd, "GET_LINES")) {
        i64 range[2];
        if (!tab || !agent_parse_i64_n(c, 1, 2, range)) {
            return agent_err(c->out, "GET_LINES", "invalid line range");
        }
        i64 sl = range[0];
        i64 el = range[1];
        b32 numbered = 0;
        if (c->argc >= NOTE_AGENT_ARG_FOUR) {
            Str opt = c->argv[NOTE_AGENT_ARG_THREE];
            Cut kv = str_cut(opt, '=');
            if (kv.ok && agent_is(kv.head, "numbered")) {
                if (!agent_parse_bool(kv.tail, &numbered)) {
                    return agent_err(c->out, "GET_LINES", "invalid numbered option");
                }
            } else if (agent_is(opt, "numbered") || agent_parse_bool(opt, &numbered)) {
                if (agent_is(opt, "numbered")) numbered = 1;
            } else {
                return agent_err(c->out, "GET_LINES", "invalid option");
            }
        }
        i64 total = doc_total_lines(&tab->doc);
        if (total <= 0) {
            (void)agent_emit_str_data(c->out, STR_EMPTY);
            sb_cstr(c->out, "OK GET_LINES start=0 end=0 count=0\n");
            return 1;
        }
        sl = i64_clamp(1, sl, total);
        el = i64_clamp(sl, el, total);
        i64 cnt = el - sl + 1;
        if (!numbered) {
            i64 off = doc_offset_from_line(&tab->doc, sl - 1);
            i64 lnext = 0;
            doc_line_bounds(&tab->doc, el - 1, 0, 0, &lnext);
            i64 len = (lnext > off) ? (lnext - off) : 0;
            (void)agent_emit_data(c->out, &tab->doc, off, i64_min(len, (i64)NOTE_AGENT_READ_MAX));
            sb_fmt(c->out, "OK GET_LINES start=%lld end=%lld count=%lld\n", (i64)sl, (i64)el, (i64)cnt);
            return 1;
        }
        char *out_buf = (char *)os_mem_alloc((usize)NOTE_LINES_OUT_CAP);
        u8 *lbuf = (u8 *)os_mem_alloc((usize)NOTE_LINE_READ_CAP);
        if (!out_buf || !lbuf) {
            os_mem_free(out_buf);
            os_mem_free(lbuf);
            return agent_err(c->out, "GET_LINES", "out of memory");
        }
        StrBuf lb = sb_from_buf(out_buf, NOTE_LINES_OUT_CAP);
        for (i64 ln = sl; ln <= el; ++ln) {
            if (lb.len + NOTE_LINES_PAD >= lb.cap) break;
            i64 got = doc_read_line(&tab->doc, ln - 1, lbuf, NOTE_LINE_READ_CAP, 0, 0);
            sb_fmt(&lb, "%lld: %.*s\n", (i64)ln, (i32)got, (const char *)lbuf);
        }
        (void)agent_emit_str_data(c->out, str_make(lb.buf, lb.len));
        os_mem_free(out_buf);
        os_mem_free(lbuf);
        sb_fmt(c->out, "OK GET_LINES start=%lld end=%lld count=%lld\n", (i64)sl, (i64)el, (i64)cnt);
        return 1;
    }
    return NOTE_AGENT_UNHANDLED;
}

/* ---- Atomic Multi-Span PATCH (PATCH_BEGIN / SPAN / SPAN_BYTES / PATCH_END) ---- */

static b32 agent_patch_push(AgentPatchBuf *p, i64 off0, i64 off1, Str payload) {
    if (!p || p->count >= NOTE_PATCH_MAX_SPANS) return 0;
    if (p->count >= p->cap) {
        i32 ncap = (p->cap > 0) ? (p->cap * NOTE_DIFF_GROW) : NOTE_PATCH_INIT_CAP;
        if (ncap > NOTE_PATCH_MAX_SPANS) ncap = NOTE_PATCH_MAX_SPANS;
        AgentPatchSpan *ns = (AgentPatchSpan *)os_mem_realloc(p->spans, (usize)ncap * sizeof(AgentPatchSpan));
        if (!ns) return 0;
        p->spans = ns;
        p->cap = ncap;
    }
    u8 *copy = 0;
    if (payload.len > 0) {
        copy = (u8 *)os_mem_alloc((usize)payload.len);
        if (!copy) return 0;
        mem_copy(copy, payload.data, (usize)payload.len);
    }
    p->spans[p->count].off0 = off0;
    p->spans[p->count].off1 = off1;
    p->spans[p->count].text = copy;
    p->spans[p->count].len = payload.len;
    p->count++;
    return 1;
}

static b32 agent_patch_check_active(AgentCtx *c, NoteTab *tab, const char *tag) {
    AgentPatchBuf *p = c->patch;
    if (!p || !p->active) {
        (void)agent_err(c->out, tag, "no active patch; call PATCH_BEGIN first");
        return 0;
    }
    if (!tab || c->target_tab != p->tab_idx) {
        p->failed = 1;
        (void)agent_err(c->out, tag, "active tab changed during patch");
        return 0;
    }
    return 1;
}

static i32 agent_cmd_patch(AgentCtx *c, NoteTab *tab) {
    Str cmd = c->argv[0];
    AgentPatchBuf *p = c->patch;
    if (agent_is(cmd, "PATCH_BEGIN")) {
        if (!tab) return agent_err(c->out, "PATCH_BEGIN", "no active tab");
        if (!p || p->active) return agent_err(c->out, "PATCH_BEGIN", "patch already active");
        agent_patch_free(p);
        p->active = 1;
        p->tab_idx = c->target_tab;
        p->start_gen = tab->doc.edit_gen;
        sb_cstr(c->out, "OK PATCH_BEGIN\n");
        return 1;
    }
    if (agent_is(cmd, "SPAN")) {
        if (!agent_patch_check_active(c, tab, "SPAN")) return 0;
        i64 args[NOTE_AGENT_ARG_THREE];
        if (c->argc < NOTE_AGENT_ARG_FIVE || !agent_parse_i64_n(c, 1, NOTE_AGENT_ARG_THREE, args)) {
            p->failed = 1;
            return agent_err(c->out, "SPAN", "invalid arguments");
        }
        i64 total = doc_total_lines(&tab->doc);
        if (args[0] < 1 || args[0] > total) {
            p->failed = 1;
            return agent_err(c->out, "SPAN", "line out of range");
        }
        i64 ls = 0;
        i64 le = 0;
        doc_line_bounds(&tab->doc, args[0] - 1, &ls, &le, 0);
        if (args[1] < 0 || args[2] < args[1] || args[2] > (le - ls)) {
            p->failed = 1;
            return agent_err(c->out, "SPAN", "column out of range");
        }
        i64 off0 = ls + args[1];
        i64 off1 = ls + args[2];
        if (!agent_patch_push(p, off0, off1, c->argv[NOTE_AGENT_ARG_FOUR])) {
            p->failed = 1;
            return agent_err(c->out, "SPAN", "patch span limit or out of memory");
        }
        sb_fmt(c->out, "OK SPAN idx=%d off0=%lld off1=%lld\n", p->count - 1, (i64)off0, (i64)off1);
        return 1;
    }
    if (agent_is(cmd, "SPAN_BYTES")) {
        if (!agent_patch_check_active(c, tab, "SPAN_BYTES")) return 0;
        i64 args[2];
        if (c->argc < NOTE_AGENT_ARG_FOUR || !agent_parse_i64_n(c, 1, 2, args)) {
            p->failed = 1;
            return agent_err(c->out, "SPAN_BYTES", "invalid arguments");
        }
        if (!agent_patch_push(p, args[0], args[1], c->argv[NOTE_AGENT_ARG_THREE])) {
            p->failed = 1;
            return agent_err(c->out, "SPAN_BYTES", "patch span limit or out of memory");
        }
        sb_fmt(c->out, "OK SPAN_BYTES idx=%d off0=%lld off1=%lld\n", p->count - 1, (i64)args[0], (i64)args[1]);
        return 1;
    }
    if (agent_is(cmd, "PATCH_END")) {
        if (!p || !p->active) return agent_err(c->out, "PATCH_END", "no active patch");
        if (p->failed) {
            agent_patch_free(p);
            return agent_err(c->out, "PATCH_END", "aborted due to invalid span");
        }
        if (!tab || c->target_tab != p->tab_idx || tab->doc.edit_gen != p->start_gen) {
            agent_patch_free(p);
            return agent_err(c->out, "PATCH_END", "document changed during patch");
        }
        for (i32 i = 0; i < p->count; ++i) {
            if (p->spans[i].off0 < 0 || p->spans[i].off0 > p->spans[i].off1 ||
                p->spans[i].off1 > tab->doc.total_bytes) {
                agent_patch_free(p);
                return agent_err(c->out, "PATCH_END", "span out of bounds");
            }
        }
        for (i32 i = 1; i < p->count; ++i) {
            AgentPatchSpan cur = p->spans[i];
            i32 j = i - 1;
            while (j >= 0 && (p->spans[j].off0 > cur.off0 ||
                              (p->spans[j].off0 == cur.off0 && p->spans[j].off1 > cur.off1))) {
                p->spans[j + 1] = p->spans[j];
                j--;
            }
            p->spans[j + 1] = cur;
        }
        for (i32 i = 1; i < p->count; ++i) {
            if (p->spans[i].off0 < p->spans[i - 1].off1) {
                agent_patch_free(p);
                return agent_err(c->out, "PATCH_END", "overlapping spans");
            }
        }
        i32 span_n = p->count;
        b32 edited = 0;
        if (span_n > 0) {
            note_undo_begin_group(&tab->doc);
            for (i32 i = span_n - 1; i >= 0; --i) {
                const AgentPatchSpan *sp = &p->spans[i];
                agent_set_sel(c->app, tab, sp->off0, sp->off1);
                if (sp->len > 0 || tab->doc.has_sel) {
                    if (doc_insert_text(&tab->doc, str_make(sp->text, sp->len), c->now, 0)) {
                        edited = 1;
                    }
                }
            }
            note_undo_end_group(&tab->doc);
        }
        agent_patch_free(p);
        if (edited) agent_mark_edited(c->app, tab, c->now);
        sb_fmt(c->out, "OK PATCH spans=%d gen=%llu bytes=%lld\n",
               span_n, (u64)tab->doc.edit_gen, (i64)tab->doc.total_bytes);
        return 1;
    }
    return NOTE_AGENT_UNHANDLED;
}
