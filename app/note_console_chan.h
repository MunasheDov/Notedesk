#pragma once

/*
 * app/note_console_chan.h — Per-Tab Output Console Channel Pool, Smart Auto-Follow,
 * Drawer Find State & Lifecycle Management (Pure C11).
 *
 * Included by app/note_console_ansi.h after basic ANSI span/snap structs.
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NCON_MAX_CHANS          = NOTE_MAX_TABS,
    NCON_CHAN_SLOTS         = NOTE_MAX_TABS + 1,
    NCON_INACTIVE_SNAP_CAP  = 4,
    NCON_FIND_TB_MIN_W      = 110,
    NCON_FIND_TB_MAX_W      = 240,
    NCON_FIND_BADGE_N       = 32,
    NCON_HDR_CAP            = 1024,
    NCON_NUM_CAP            = 24,
    NCON_MENU_MIN_W         = 180,
    NCON_MENU_MAX_W         = 340,
    NCON_MENU_ROW_MIN_H     = 22,
    NCON_MENU_PAD           = 4,
    NCON_MENU_CLOSE_MIN_W   = 20,
    NCON_CHIP_MAX_W         = 220,
    NCON_CHIP_MIN_W         = 64,
};

static const f32 NCON_FIND_TB_W_DP     = 190.0f;
static const f64 NCON_HBAR_HALF        = 0.5;
static const f32 NCON_MENU_ROW_H_DP    = 24.0f;
static const f32 NCON_MENU_CLOSE_W_DP  = 22.0f;

typedef struct {
    u64             tab_uid;
    u64             last_used_seq;
    char            tab_label[NOTE_TITLE_CAP];
    b32             has_run;
    b32             is_open;
    b32             last_timed_out;
    i32             last_exit_code;
    i32             last_elapsed_ms;
    i32             last_diag_count;
    char            last_cmd[NCON_CMD_CAP];
    char            last_cwd[PATH_CAP];
    NoteDoc         doc;
    NoteAnsiSpan   *spans;
    i32             span_count;
    i32             span_cap;
    NoteAnsiStyle  *styles;
    i32             style_count;
    i32             style_cap;
    NoteConsoleSnap snaps[NCON_SNAP_CAP];
    i32             snap_next;
    u64             snap_seq;
    ScrollState     scroll;
    i32             scroll_x;
    b32             selecting;
    i32             click_count;
    f64             last_click_sec;
    i32             last_click_x;
    i32             last_click_y;
    i32             last_view_h;
    i32             last_wrap_w;
    b32             scroll_to_cursor;
    b32             scroll_to_end;
    i32            *wrap_prefix;
    i32             wrap_lines;
    i32             wrap_cap;
    i32             wrap_total;
    u64             wrap_gen;
    i32             wrap_fpx;
    i32             wrap_w;
    b32             wrap_on;
    i32             max_line_px;
} NoteConsoleChan;

typedef struct {
    b32              open;
    b32              word_wrap;
    b32              append_mode;
    b32              pinned;
    u64              open_tab_uid;
    u64              last_tab_uid;
    ConsoleChanH     active_chan;
    b32              chan_menu_open;
    u64              use_seq;
    b32              find_open;
    b32              find_focused;
    b32              dragging_hbar;
    i32              hbar_grab_x;
    TextBox          find_box;
    u64              find_hash;
    i32              match_count;
    i64              match_lo;
    i64              match_hi;
    NoteConsoleChan *chans[NCON_CHAN_SLOTS]; /* slot 0 ALWAYS NULL (zero-is-empty) */
} NoteConsoleMgr;

/* ---- Manager & Channel Pool Accessors ---- */

static NoteConsoleMgr *ncon_mgr_get(const NoteApp *app) {
    const NoteAppV3State *v3 = note_app_v3_get(app);
    return v3 ? (NoteConsoleMgr *)v3->console : 0;
}

static NoteConsoleMgr *ncon_mgr_ensure(NoteApp *app) {
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (!v3) return 0;
    if (!v3->console) {
        NoteConsoleMgr *mgr = (NoteConsoleMgr *)os_mem_calloc(1, sizeof(NoteConsoleMgr));
        if (!mgr) return 0;
        mgr->word_wrap = 1;
        mgr->active_chan = console_chan_h_nil();
        mgr->match_lo = IDX_NONE;
        mgr->match_hi = IDX_NONE;
        v3->console = mgr;
    }
    return (NoteConsoleMgr *)v3->console;
}

static NoteConsoleChan *ncon_chan_at(const NoteConsoleMgr *mgr, ConsoleChanH h) {
    u8 raw = console_chan_h_raw(h);
    if (!mgr || raw == 0u || raw > (u8)NCON_MAX_CHANS) return 0;
    return mgr->chans[raw];
}

static NoteConsoleChan *ncon_active_chan(const NoteApp *app) {
    const NoteConsoleMgr *mgr = ncon_mgr_get(app);
    return mgr ? ncon_chan_at(mgr, mgr->active_chan) : 0;
}

typedef NoteConsoleChan NoteConsoleState;

static NoteConsoleState *ncon_get(const NoteApp *app) {
    return ncon_active_chan(app);
}

static ConsoleChanH ncon_find_chan_h_by_uid(const NoteConsoleMgr *mgr, u64 tab_uid) {
    if (!mgr || tab_uid == 0u) return console_chan_h_nil();
    for (i32 i = 1; i <= NCON_MAX_CHANS; ++i) {
        if (mgr->chans[i] && mgr->chans[i]->tab_uid == tab_uid) {
            return console_chan_h_make((u8)i);
        }
    }
    return console_chan_h_nil();
}

static Str ncon_basename_of(Str path) {
    isize sep = IDX_NONE;
    for (isize i = path.len - 1; i >= 0; --i) {
        if (path.data[i] == '/' || path.data[i] == '\\') {
            sep = i;
            break;
        }
    }
    if (sep >= 0 && sep + 1 < path.len) return str_slice(path, sep + 1, path.len);
    return path;
}

static Str ncon_tab_display_label(const NoteTab *tab) {
    if (!tab) return STR("Console");
    if (!tab->is_scratch && !tab->is_virtual_doc && tab->path[0]) {
        Str base = ncon_basename_of(str_from_cstr(tab->path));
        if (base.len > 0) return base;
    }
    if (tab->display_title[0]) return str_from_cstr(tab->display_title);
    if (tab->path[0]) {
        Str base = ncon_basename_of(str_from_cstr(tab->path));
        if (base.len > 0) return base;
    }
    return STR("Untitled");
}

static Str ncon_chan_label(const NoteApp *app, const NoteConsoleChan *ch) {
    if (!ch) return STR("Output");
    if (app && ch->tab_uid != 0u) {
        i32 ti = note_app_find_tab_by_uid(app, ch->tab_uid);
        if (ti >= 0 && ti < app->tab_count) {
            return ncon_tab_display_label(&app->tabs[ti]);
        }
    }
    return ch->tab_label[0] ? str_from_cstr(ch->tab_label) : STR("Console");
}

static void ncon_chan_free_body(NoteConsoleChan *ch) {
    if (!ch) return;
    doc_free(&ch->doc);
    os_mem_free(ch->spans);
    os_mem_free(ch->styles);
    os_mem_free(ch->wrap_prefix);
    for (i32 i = 0; i < NCON_SNAP_CAP; ++i) {
        os_mem_free(ch->snaps[i].spans);
    }
    os_mem_free(ch);
}

static void ncon_trim_snaps(NoteConsoleChan *ch, i32 max_keep) {
    if (!ch) return;
    if (max_keep < 0) max_keep = 0;
    for (;;) {
        i32 valid_cnt = 0;
        i32 oldest_i = IDX_NONE;
        for (i32 i = 0; i < NCON_SNAP_CAP; ++i) {
            if (!ch->snaps[i].valid) continue;
            valid_cnt++;
            if (oldest_i < 0 || ch->snaps[i].seq < ch->snaps[oldest_i].seq) {
                oldest_i = i;
            }
        }
        if (valid_cnt <= max_keep || oldest_i < 0) break;
        os_mem_free(ch->snaps[oldest_i].spans);
        ch->snaps[oldest_i].spans = 0;
        ch->snaps[oldest_i].count = 0;
        ch->snaps[oldest_i].valid = 0;
        ch->snaps[oldest_i].seq = 0u;
    }
}

static void ncon_reset_find_matches(NoteConsoleMgr *mgr) {
    if (!mgr) return;
    mgr->find_hash = 0u;
    mgr->match_count = 0;
    mgr->match_lo = IDX_NONE;
    mgr->match_hi = IDX_NONE;
}

static void ncon_select_chan(NoteConsoleMgr *mgr, ConsoleChanH next_h) {
    if (!mgr) return;
    if (console_chan_h_eq(mgr->active_chan, next_h)) {
        NoteConsoleChan *cur = ncon_chan_at(mgr, next_h);
        if (cur) cur->last_used_seq = ++mgr->use_seq;
        return;
    }
    NoteConsoleChan *prev = ncon_chan_at(mgr, mgr->active_chan);
    if (prev) {
        prev->selecting = 0;
        ncon_trim_snaps(prev, NCON_INACTIVE_SNAP_CAP);
    }
    mgr->active_chan = next_h;
    mgr->chan_menu_open = 0;
    mgr->dragging_hbar = 0;
    ncon_reset_find_matches(mgr);
    NoteConsoleChan *cur = ncon_chan_at(mgr, next_h);
    if (cur) cur->last_used_seq = ++mgr->use_seq;
}

static ConsoleChanH ncon_pick_fallback_chan(const NoteApp *app, const NoteConsoleMgr *mgr, u64 exclude_uid) {
    if (!mgr) return console_chan_h_nil();
    if (app && app->tabs && app->active_tab >= 0 && app->active_tab < app->tab_count) {
        const NoteTab *act = &app->tabs[app->active_tab];
        if (act->tab_uid != 0u && act->tab_uid != exclude_uid) {
            ConsoleChanH ah = ncon_find_chan_h_by_uid(mgr, act->tab_uid);
            if (!console_chan_h_is_nil(ah)) return ah;
        }
    }
    i32 best_i = IDX_NONE;
    for (i32 i = 1; i <= NCON_MAX_CHANS; ++i) {
        if (!mgr->chans[i]) continue;
        if (best_i < 0 || mgr->chans[i]->last_used_seq > mgr->chans[best_i]->last_used_seq) {
            best_i = i;
        }
    }
    return (best_i > 0) ? console_chan_h_make((u8)best_i) : console_chan_h_nil();
}

static void ncon_drop_chan_h(NoteApp *app, NoteConsoleMgr *mgr, ConsoleChanH h, u64 closing_uid) {
    u8 raw = console_chan_h_raw(h);
    if (!mgr || raw == 0u || raw > (u8)NCON_MAX_CHANS || !mgr->chans[raw]) return;
    b32 was_active = console_chan_h_eq(mgr->active_chan, h);
    ncon_chan_free_body(mgr->chans[raw]);
    mgr->chans[raw] = 0;
    if (was_active) {
        mgr->active_chan = console_chan_h_nil();
        mgr->pinned = 0;
        mgr->chan_menu_open = 0;
        mgr->dragging_hbar = 0;
        ncon_reset_find_matches(mgr);
        ConsoleChanH fb = ncon_pick_fallback_chan(app, mgr, closing_uid);
        if (!console_chan_h_is_nil(fb)) {
            mgr->active_chan = fb;
            NoteConsoleChan *nc = ncon_chan_at(mgr, fb);
            if (nc) nc->last_used_seq = ++mgr->use_seq;
        }
    }
    if (app) {
        app->fast_paint.valid = 0;
        app->immediate_redraw = 1;
    }
}

static NoteConsoleChan *ncon_ensure_chan_for_tab(NoteApp *app, u64 tab_uid, Str tab_label,
                                                 ConsoleChanH *out_h) {
    if (out_h) *out_h = console_chan_h_nil();
    NoteConsoleMgr *mgr = ncon_mgr_ensure(app);
    if (!mgr) return 0;

    if (tab_uid != 0u) {
        ConsoleChanH existing = ncon_find_chan_h_by_uid(mgr, tab_uid);
        if (!console_chan_h_is_nil(existing)) {
            NoteConsoleChan *ch = ncon_chan_at(mgr, existing);
            if (ch) {
                if (tab_label.len > 0) cstr_copy(ch->tab_label, NOTE_TITLE_CAP, tab_label);
                ch->last_used_seq = ++mgr->use_seq;
            }
            if (out_h) *out_h = existing;
            return ch;
        }
    } else {
        NoteConsoleChan *cur = ncon_chan_at(mgr, mgr->active_chan);
        if (cur && cur->tab_uid == 0u) {
            if (tab_label.len > 0) cstr_copy(cur->tab_label, NOTE_TITLE_CAP, tab_label);
            cur->last_used_seq = ++mgr->use_seq;
            if (out_h) *out_h = mgr->active_chan;
            return cur;
        }
    }

    i32 slot = IDX_NONE;
    for (i32 i = 1; i <= NCON_MAX_CHANS; ++i) {
        if (!mgr->chans[i]) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        /* Pool full: evict oldest orphan first, else least-recently-used channel */
        i32 evict = 1;
        b32 evict_orphan = 0;
        for (i32 i = 1; i <= NCON_MAX_CHANS; ++i) {
            NoteConsoleChan *c = mgr->chans[i];
            if (!c) continue;
            b32 is_orphan = (c->tab_uid == 0u || note_app_find_tab_by_uid(app, c->tab_uid) < 0) ? 1 : 0;
            if (i == 1) {
                evict = 1;
                evict_orphan = is_orphan;
            } else if ((is_orphan && !evict_orphan) ||
                       (is_orphan == evict_orphan && c->last_used_seq < mgr->chans[evict]->last_used_seq)) {
                evict = i;
                evict_orphan = is_orphan;
            }
        }
        ncon_drop_chan_h(app, mgr, console_chan_h_make((u8)evict), 0u);
        slot = evict;
    }

    NoteConsoleChan *ch = (NoteConsoleChan *)os_mem_calloc(1, sizeof(NoteConsoleChan));
    if (!ch) return 0;
    doc_init(&ch->doc);
    ch->tab_uid = tab_uid;
    ch->last_used_seq = ++mgr->use_seq;
    if (tab_label.len > 0) cstr_copy(ch->tab_label, NOTE_TITLE_CAP, tab_label);
    else cstr_copy_cstr(ch->tab_label, NOTE_TITLE_CAP, "Console");
    mgr->chans[slot] = ch;
    ConsoleChanH h = console_chan_h_make((u8)slot);
    if (out_h) *out_h = h;
    return ch;
}

static NoteConsoleChan *ncon_ensure_active_chan(NoteApp *app) {
    NoteConsoleMgr *mgr = ncon_mgr_ensure(app);
    if (!mgr) return 0;
    NoteConsoleChan *ch = ncon_chan_at(mgr, mgr->active_chan);
    if (ch) return ch;
    const NoteTab *tab = note_app_active_tab(app);
    u64 uid = tab ? tab->tab_uid : 0u;
    Str lbl = ncon_tab_display_label(tab);
    ConsoleChanH h = console_chan_h_nil();
    ch = ncon_ensure_chan_for_tab(app, uid, lbl, &h);
    if (ch && !console_chan_h_is_nil(h)) {
        if (mgr->open) ch->is_open = 1;
        ncon_select_chan(mgr, h);
    }
    return ch;
}

/* ---- Drawer-Scoped Find Helper ---- */

static b32 ncon_find_step(NoteConsoleMgr *mgr, NoteConsoleChan *ch, i32 dir) {
    if (!mgr || !ch) {
        ncon_reset_find_matches(mgr);
        return 0;
    }
    Str q = textbox_str(&mgr->find_box);
    mgr->find_hash = hash64_str(q) ^ ch->doc.edit_gen ^ (u64)ch->doc.total_bytes ^ ch->tab_uid;
    if (q.len <= 0 || ch->doc.total_bytes <= 0) {
        mgr->match_count = 0;
        mgr->match_lo = IDX_NONE;
        mgr->match_hi = IDX_NONE;
        return 0;
    }
    mgr->match_count = doc_count_matches(&ch->doc, q, 0, NOTE_MAX_FIND_COUNT);
    if (mgr->match_count <= 0) {
        mgr->match_lo = IDX_NONE;
        mgr->match_hi = IDX_NONE;
        return 0;
    }
    i64 from = (dir > 0) ? ((mgr->match_hi >= 0) ? mgr->match_hi : ch->doc.cursor)
                         : ((dir < 0) ? ((mgr->match_lo >= 0) ? mgr->match_lo : ch->doc.cursor) : 0);
    i64 lo = 0;
    i64 hi = 0;
    if (!doc_find_next(&ch->doc, q, from, 0, dir < 0, &lo, &hi)) return 0;
    mgr->match_lo = lo;
    mgr->match_hi = hi;
    ch->doc.sel_anchor = lo;
    ch->doc.cursor = hi;
    ch->doc.has_sel = (hi > lo) ? 1 : 0;
    ch->scroll_to_cursor = 1;
    return 1;
}

/* ---- Public Lifecycle, Smart Auto-Follow & Query APIs ---- */

void note_console_free(NoteApp *app) {
    NoteAppV3State *v3 = app ? (NoteAppV3State *)app->v3_app : 0;
    if (!v3 || !v3->console) return;
    NoteConsoleMgr *mgr = (NoteConsoleMgr *)v3->console;
    for (i32 i = 1; i <= NCON_MAX_CHANS; ++i) {
        if (mgr->chans[i]) {
            ncon_chan_free_body(mgr->chans[i]);
            mgr->chans[i] = 0;
        }
    }
    os_mem_free(mgr);
    v3->console = 0;
}

void note_console_on_tab_closed(NoteApp *app, u64 tab_uid) {
    NoteConsoleMgr *mgr = ncon_mgr_get(app);
    if (!mgr || tab_uid == 0u) return;
    if (mgr->open_tab_uid == tab_uid) mgr->open_tab_uid = 0u;
    if (mgr->last_tab_uid == tab_uid) mgr->last_tab_uid = 0u;
    ConsoleChanH h = ncon_find_chan_h_by_uid(mgr, tab_uid);
    if (console_chan_h_is_nil(h)) return;
    ncon_drop_chan_h(app, mgr, h, tab_uid);
}

void note_console_on_tab_switched(NoteApp *app, u64 tab_uid) {
    NoteConsoleMgr *mgr = ncon_mgr_get(app);
    if (!mgr) return;
    mgr->chan_menu_open = 0;
    mgr->last_tab_uid = tab_uid;
    if (mgr->pinned || tab_uid == 0u) return;
    ConsoleChanH target = ncon_find_chan_h_by_uid(mgr, tab_uid);
    if (!console_chan_h_is_nil(target)) {
        ncon_select_chan(mgr, target);
        NoteConsoleChan *ch = ncon_chan_at(mgr, target);
        b32 want_open = (ch && ch->is_open) ? 1 : 0;
        mgr->open = want_open;
        mgr->open_tab_uid = want_open ? tab_uid : 0u;
    } else {
        ncon_select_chan(mgr, console_chan_h_nil());
        mgr->open = (mgr->open_tab_uid == tab_uid) ? 1 : 0;
    }
    if (!mgr->open && app) {
        if (app->focus == FOCUS_CONSOLE) app->focus = FOCUS_EDITOR;
        NoteAppV3State *v3 = (NoteAppV3State *)app->v3_app;
        if (v3) v3->console_rect = rect_make(0, 0, 0, 0);
    }
    if (app) {
        app->fast_paint.valid = 0;
        app->immediate_redraw = 1;
    }
}

static inline void note_console_sync_active_tab(NoteApp *app) {
    NoteConsoleMgr *mgr = ncon_mgr_get(app);
    if (!mgr || !app) return;
    const NoteTab *act = note_app_active_tab(app);
    u64 uid = act ? act->tab_uid : 0u;
    if (uid != mgr->last_tab_uid) {
        note_console_on_tab_switched(app, uid);
    }
}

b32 note_console_is_open(const NoteApp *app) {
    const NoteConsoleMgr *mgr = ncon_mgr_get(app);
    return (mgr && mgr->open) ? 1 : 0;
}

void note_console_set_open(NoteApp *app, b32 open, b32 focus_console) {
    if (!app) return;
    NoteConsoleMgr *mgr = open ? ncon_mgr_ensure(app) : ncon_mgr_get(app);
    if (!mgr) return;
    const NoteTab *act = note_app_active_tab(app);
    u64 active_uid = act ? act->tab_uid : 0u;
    if (open) {
        mgr->open = 1;
        mgr->open_tab_uid = active_uid;
        mgr->last_tab_uid = active_uid;
        if (!mgr->pinned) {
            ConsoleChanH th = (active_uid != 0u) ? ncon_find_chan_h_by_uid(mgr, active_uid) : mgr->active_chan;
            if (!console_chan_h_is_nil(th)) {
                ncon_select_chan(mgr, th);
                NoteConsoleChan *ch = ncon_chan_at(mgr, th);
                if (ch) ch->is_open = 1;
            } else {
                ncon_select_chan(mgr, console_chan_h_nil());
            }
        } else {
            NoteConsoleChan *ch = ncon_chan_at(mgr, mgr->active_chan);
            if (ch) ch->is_open = 1;
        }
        if (focus_console) {
            app->focus = FOCUS_CONSOLE;
            app->caret_blink_epoch = app->last_time_sec;
            app->caret_visible = 1;
        }
    } else {
        mgr->open = 0;
        mgr->open_tab_uid = 0u;
        mgr->chan_menu_open = 0;
        NoteConsoleChan *ch = ncon_chan_at(mgr, mgr->active_chan);
        if (ch) ch->is_open = 0;
        if (app->focus == FOCUS_CONSOLE) {
            app->focus = FOCUS_EDITOR;
        }
        NoteAppV3State *v3 = (NoteAppV3State *)app->v3_app;
        if (v3) v3->console_rect = rect_make(0, 0, 0, 0);
    }
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
}

void note_console_toggle(NoteApp *app) {
    if (!app) return;
    NoteConsoleMgr *mgr = ncon_mgr_ensure(app);
    if (!mgr) return;
    if (!mgr->open) {
        note_console_set_open(app, 1, 1);
    } else if (app->focus != FOCUS_CONSOLE) {
        app->focus = FOCUS_CONSOLE;
        app->caret_blink_epoch = app->last_time_sec;
        app->caret_visible = 1;
        app->fast_paint.valid = 0;
        app->immediate_redraw = 1;
    } else {
        note_console_set_open(app, 0, 0);
    }
}

void note_console_set_append(NoteApp *app, b32 append_mode) {
    NoteConsoleMgr *mgr = ncon_mgr_ensure(app);
    if (!mgr) return;
    mgr->append_mode = append_mode ? 1 : 0;
    app->fast_paint.valid = 0;
}

b32 note_console_is_append(const NoteApp *app) {
    const NoteConsoleMgr *mgr = ncon_mgr_get(app);
    return (mgr && mgr->append_mode) ? 1 : 0;
}

void note_console_set_pinned(NoteApp *app, b32 pinned) {
    NoteConsoleMgr *mgr = ncon_mgr_ensure(app);
    if (!mgr) return;
    mgr->pinned = pinned ? 1 : 0;
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
}

b32 note_console_is_pinned(const NoteApp *app) {
    const NoteConsoleMgr *mgr = ncon_mgr_get(app);
    return (mgr && mgr->pinned) ? 1 : 0;
}

i32 note_console_chan_count(const NoteApp *app) {
    const NoteConsoleMgr *mgr = ncon_mgr_get(app);
    if (!mgr) return 0;
    i32 cnt = 0;
    for (i32 i = 1; i <= NCON_MAX_CHANS; ++i) {
        if (mgr->chans[i]) cnt++;
    }
    return cnt;
}

ConsoleChanH note_console_active_chan_h(const NoteApp *app) {
    const NoteConsoleMgr *mgr = ncon_mgr_get(app);
    return mgr ? mgr->active_chan : console_chan_h_nil();
}

b32 note_console_active_meta(const NoteApp *app, u64 *out_uid, i32 *out_exit_code,
                             char *out_cmd, isize cmd_cap) {
    const NoteConsoleChan *ch = ncon_active_chan(app);
    if (!ch) return 0;
    if (out_uid) *out_uid = ch->tab_uid;
    if (out_exit_code) *out_exit_code = ch->last_exit_code;
    if (out_cmd && cmd_cap > 0) cstr_copy_cstr(out_cmd, cmd_cap, ch->last_cmd);
    return 1;
}

i32 note_console_snap_count_for_uid(const NoteApp *app, u64 tab_uid) {
    const NoteConsoleMgr *mgr = ncon_mgr_get(app);
    if (!mgr) return 0;
    ConsoleChanH h = ncon_find_chan_h_by_uid(mgr, tab_uid);
    const NoteConsoleChan *ch = ncon_chan_at(mgr, h);
    if (!ch) return 0;
    i32 cnt = 0;
    for (i32 i = 0; i < NCON_SNAP_CAP; ++i) {
        if (ch->snaps[i].valid) cnt++;
    }
    return cnt;
}

static Str ncon_chan_read_text(const NoteConsoleChan *ch, Arena *a) {
    if (!ch || !a || ch->doc.total_bytes <= 0) return STR_EMPTY;
    i64 len = ch->doc.total_bytes;
    u8 *buf = arena_push_raw(a, u8, (isize)len + 1);
    i64 got = doc_read_bytes(&ch->doc, 0, buf, len);
    buf[got] = 0;
    return str_make(buf, (isize)got);
}

static Str note_console_get_text_for_uid(const NoteApp *app, u64 tab_uid, Arena *a) {
    const NoteConsoleMgr *mgr = ncon_mgr_get(app);
    if (!mgr || !a) return STR_EMPTY;
    ConsoleChanH h = ncon_find_chan_h_by_uid(mgr, tab_uid);
    const NoteConsoleChan *ch = ncon_chan_at(mgr, h);
    return ncon_chan_read_text(ch, a);
}

b32 note_console_ux_query_find(const NoteApp *app, b32 *out_open, b32 *out_focused,
                               i32 *out_matches, i64 *out_lo, i64 *out_hi) {
    const NoteConsoleMgr *mgr = ncon_mgr_get(app);
    if (!mgr) return 0;
    if (out_open) *out_open = mgr->find_open;
    if (out_focused) *out_focused = mgr->find_focused;
    if (out_matches) *out_matches = mgr->match_count;
    if (out_lo) *out_lo = mgr->match_lo;
    if (out_hi) *out_hi = mgr->match_hi;
    return 1;
}

f32 note_console_scroll_y(const NoteApp *app) {
    const NoteConsoleChan *ch = ncon_active_chan(app);
    return ch ? ch->scroll.target_y : 0.0f;
}

/* ---- Wrap-Prefix Cache & Clipboard Helpers ---- */

static void ncon_sync_wrap_cache(const NoteConsoleMgr *mgr, NoteConsoleChan *ch, i32 fpx, i32 wrap_w) {
    if (!mgr || !ch) return;
    i64 tot64 = doc_total_lines(&ch->doc);
    i32 tot = (i32)i64_clamp(1, tot64, (i64)I32_MAX);
    if (!mgr->word_wrap) {
        ch->wrap_total = tot;
        ch->wrap_on = 0;
        ch->wrap_gen = ch->doc.edit_gen;
        return;
    }
    i32 eff_w = i32_max(NCON_MIN_WRAP_W, wrap_w);
    if (ch->wrap_on && ch->wrap_prefix && ch->wrap_lines == tot &&
        ch->wrap_gen == ch->doc.edit_gen && ch->wrap_fpx == fpx && ch->wrap_w == eff_w) {
        return;
    }
    if (tot + 1 > ch->wrap_cap) {
        i32 ncap = i32_max(tot + 1, ch->wrap_cap > 0 ? ch->wrap_cap * 2 : NCON_SNAP_INIT_CAP);
        i32 *np = (i32 *)os_mem_alloc((usize)ncap * sizeof(i32));
        if (!np) {
            ch->wrap_total = tot;
            return;
        }
        os_mem_free(ch->wrap_prefix);
        ch->wrap_prefix = np;
        ch->wrap_cap = ncap;
    }
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(sc.arena, u8, NOTE_LINE_READ_CAP);
    NoteWrapSeg *segs = arena_push_raw(sc.arena, NoteWrapSeg, NOTE_WRAP_MAX_SEGS);
    i32 sum = 0;
    for (i32 ln = 0; ln < tot; ++ln) {
        ch->wrap_prefix[ln] = sum;
        i64 got = doc_read_line(&ch->doc, (i64)ln, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        i32 nseg = (got > 0) ? note_wrap_line(str_make(lbuf, (isize)got), OS_FONT_CODE, fpx,
                                              NCON_TAB_W, eff_w, segs, NOTE_WRAP_MAX_SEGS)
                             : 1;
        sum += i32_max(1, nseg);
    }
    ch->wrap_prefix[tot] = sum;
    ch->wrap_lines = tot;
    ch->wrap_total = i32_max(1, sum);
    ch->wrap_gen = ch->doc.edit_gen;
    ch->wrap_fpx = fpx;
    ch->wrap_w = eff_w;
    ch->wrap_on = 1;
    scratch_end(sc);
}

static i32 ncon_total_vis_rows(const NoteConsoleMgr *mgr, NoteConsoleChan *ch, i32 fpx, i32 wrap_w) {
    if (!ch) return 1;
    ncon_sync_wrap_cache(mgr, ch, fpx, wrap_w);
    return i32_max(1, ch->wrap_total);
}

static i64 ncon_line_for_vrow(const NoteConsoleMgr *mgr, const NoteConsoleChan *ch,
                              i32 vrow, i32 *out_vrow_start) {
    if (!ch) {
        if (out_vrow_start) *out_vrow_start = 0;
        return 0;
    }
    if (!mgr->word_wrap || !ch->wrap_prefix || ch->wrap_lines <= 0) {
        i64 ln = i64_clamp(0, (i64)vrow, i64_max(0, doc_total_lines(&ch->doc) - 1));
        if (out_vrow_start) *out_vrow_start = (i32)ln;
        return ln;
    }
    i32 lo = 0;
    i32 hi = ch->wrap_lines - 1;
    while (lo < hi) {
        i32 mid = lo + (hi - lo + 1) / 2;
        if (ch->wrap_prefix[mid] <= vrow) lo = mid;
        else hi = mid - 1;
    }
    if (out_vrow_start) *out_vrow_start = ch->wrap_prefix[lo];
    return (i64)lo;
}

static i32 ncon_cursor_vis_row(const NoteConsoleMgr *mgr, NoteConsoleChan *ch, i32 fpx, i32 wrap_w) {
    if (!ch) return 0;
    i64 cur_ln = doc_line_from_offset(&ch->doc, ch->doc.cursor);
    if (!mgr->word_wrap) return (i32)i64_max(0, cur_ln);
    ncon_sync_wrap_cache(mgr, ch, fpx, wrap_w);
    i32 r = (ch->wrap_prefix && cur_ln >= 0 && cur_ln < (i64)ch->wrap_lines)
                ? ch->wrap_prefix[(i32)cur_ln]
                : (i32)i64_max(0, cur_ln);
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(sc.arena, u8, NOTE_LINE_READ_CAP);
    NoteWrapSeg *segs = arena_push_raw(sc.arena, NoteWrapSeg, NOTE_WRAP_MAX_SEGS);
    i64 ls = 0;
    i64 got = doc_read_line(&ch->doc, cur_ln, lbuf, NOTE_LINE_READ_CAP, &ls, 0);
    i32 nseg = i32_max(1, note_wrap_line(str_make(lbuf, (isize)got), OS_FONT_CODE, fpx, NCON_TAB_W,
                                         i32_max(NCON_MIN_WRAP_W, wrap_w), segs, NOTE_WRAP_MAX_SEGS));
    i32 rel = (i32)i64_clamp(0, ch->doc.cursor - ls, got);
    for (i32 si = 0; si < nseg; ++si) {
        if (rel >= segs[si].start && (rel < segs[si].end || si == nseg - 1)) {
            r += si;
            break;
        }
    }
    scratch_end(sc);
    return r;
}

static void ncon_copy_to_clipboard(const NoteConsoleChan *ch, b32 all_text) {
    if (!ch || ch->doc.total_bytes <= 0) return;
    i64 lo = 0;
    i64 hi = ch->doc.total_bytes;
    if (!all_text) {
        if (!doc_sel_range(&ch->doc, &lo, &hi)) {
            i64 ln = doc_line_from_offset(&ch->doc, ch->doc.cursor);
            i64 le = 0;
            doc_line_bounds(&ch->doc, ln, &lo, &le, &hi);
        }
    }
    if (hi <= lo) return;
    i64 len = hi - lo;
    u8 *tmp = (u8 *)os_mem_alloc((usize)len);
    if (!tmp) return;
    i64 got = doc_read_bytes(&ch->doc, lo, tmp, len);
    os_clipboard_set(str_make(tmp, (isize)got));
    os_mem_free(tmp);
}
