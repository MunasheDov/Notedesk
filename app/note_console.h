#pragma once

/*
 * app/note_console.h — Bottom Dock Output Console Full Editable Text Box,
 * Task Run Recording, Header Toolbar & Clickable Links (Pure C11).
 *
 * Included by app/note_views_dock.h right after app/note_tasks.h.
 */

#include "app/note_console_ansi.h"

enum { NCON_UX_SLOTS = 4, NCON_FIND_TB_MIN_W = 110, NCON_FIND_TB_MAX_W = 240, NCON_FIND_BADGE_N = 32 };
static const f32 NCON_FIND_TB_W_DP = 190.0f;
static const f64 NCON_HBAR_HALF    = 0.5;
typedef struct {
    const NoteConsoleState *con;
    u64     use_seq, find_hash;
    b32     find_open, find_focused, dragging_hbar;
    TextBox find_box;
    i32     match_count, max_line_px, hbar_grab_x;
    i64     match_lo, match_hi;
} NoteConUxState;
static NoteConUxState g_ncon_ux_slots[NCON_UX_SLOTS];
static u64            g_ncon_ux_seq = 0u;
static NoteConUxState *ncon_ux_get(const NoteConsoleState *con, b32 create) {
    if (!con) return 0;
    i32 free_i = IDX_NONE, old_i = 0;
    for (i32 i = 0; i < NCON_UX_SLOTS; ++i) {
        if (g_ncon_ux_slots[i].con == con) {
            g_ncon_ux_slots[i].use_seq = ++g_ncon_ux_seq;
            return &g_ncon_ux_slots[i];
        }
        if (!g_ncon_ux_slots[i].con && free_i < 0) free_i = i;
        if (g_ncon_ux_slots[i].use_seq < g_ncon_ux_slots[old_i].use_seq) old_i = i;
    }
    if (!create) return 0;
    i32 idx = (free_i >= 0) ? free_i : old_i;
    mem_zero(&g_ncon_ux_slots[idx], sizeof(NoteConUxState));
    g_ncon_ux_slots[idx].con = con;
    g_ncon_ux_slots[idx].use_seq = ++g_ncon_ux_seq;
    g_ncon_ux_slots[idx].match_lo = g_ncon_ux_slots[idx].match_hi = IDX_NONE;
    return &g_ncon_ux_slots[idx];
}
static b32 ncon_find_step(NoteConsoleState *con, NoteConUxState *ux, i32 dir) {
    if (!con || !ux) return 0;
    Str q = textbox_str(&ux->find_box);
    ux->find_hash = hash64_str(q) ^ con->doc.edit_gen ^ (u64)con->doc.total_bytes;
    if (q.len <= 0 || con->doc.total_bytes <= 0) {
        ux->match_count = 0;
        ux->match_lo = ux->match_hi = IDX_NONE;
        return 0;
    }
    ux->match_count = doc_count_matches(&con->doc, q, 0, NOTE_MAX_FIND_COUNT);
    if (ux->match_count <= 0) {
        ux->match_lo = ux->match_hi = IDX_NONE;
        return 0;
    }
    i64 from = (dir > 0) ? ((ux->match_hi >= 0) ? ux->match_hi : con->doc.cursor)
                         : ((dir < 0) ? ((ux->match_lo >= 0) ? ux->match_lo : con->doc.cursor) : 0);
    i64 lo = 0, hi = 0;
    if (!doc_find_next(&con->doc, q, from, 0, dir < 0, &lo, &hi)) return 0;
    ux->match_lo = lo;
    ux->match_hi = hi;
    con->doc.sel_anchor = lo;
    con->doc.cursor = hi;
    con->doc.has_sel = (hi > lo) ? 1 : 0;
    con->scroll_to_cursor = 1;
    return 1;
}

/* ---- Task Run Recording & Undoable Clear ---- */

b32 note_console_clear(NoteApp *app, f64 now_sec) {
    NoteConsoleState *con = ncon_ensure(app);
    if (!con) return 0;
    if (con->doc.total_bytes <= 0) return 0;
    ncon_save_snap(con);
    b32 ok = doc_replace_range(&con->doc, 0, con->doc.total_bytes, STR_EMPTY, 0, 0, 0, now_sec);
    if (ok) {
        con->span_count = 0;
        ncon_save_snap(con);
        con->scroll.cur_y = 0.0f;
        con->scroll.target_y = 0.0f;
        con->scroll_x = 0;
        app->fast_paint.valid = 0;
        app->immediate_redraw = 1;
    }
    return ok;
}

void note_console_record_run(NoteApp *app, Str cmd, Str cwd, Str raw_out,
                             i32 exit_code, b32 timed_out, i32 elapsed_ms,
                             i32 diag_count, b32 auto_open, f64 now_sec) {
    if (!app) return;
    NoteConsoleState *con = ncon_ensure(app);
    if (!con) return;

    con->has_run = 1;
    con->last_exit_code = exit_code;
    con->last_timed_out = timed_out ? 1 : 0;
    con->last_elapsed_ms = elapsed_ms;
    con->last_diag_count = diag_count;
    cstr_copy(con->last_cmd, NCON_CMD_CAP, cmd);
    cstr_copy(con->last_cwd, PATH_CAP, cwd);

    ArenaTemp sc = scratch_begin(0, 0);
    b32 do_append = (con->append_mode && con->doc.total_bytes > 0) ? 1 : 0;
    char *hdr_b = arena_push_raw(sc.arena, char, NTASK_HDR_CAP);
    char ex_s[NTASK_NUM_CAP];
    if (timed_out) cstr_copy_cstr(ex_s, NTASK_NUM_CAP, "timeout");
    else cstr_fmt(ex_s, NTASK_NUM_CAP, "%d", exit_code);
    isize hlen = 0;
    if (do_append) {
        hlen = cstr_fmt(hdr_b, NTASK_HDR_CAP,
                        "\n\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80 $ %.*s [exit: %s, %d ms] \xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\n",
                        (i32)cmd.len, cmd.cdata ? cmd.cdata : "", ex_s, elapsed_ms);
    } else {
        hlen = cstr_fmt(hdr_b, NTASK_HDR_CAP,
                        "$ %.*s\n[cwd: %.*s]  [exit: %s]  [elapsed: %d ms]\n",
                        (i32)cmd.len, cmd.cdata ? cmd.cdata : "",
                        (i32)(cwd.len > 0 ? cwd.len : 1), cwd.len > 0 ? cwd.cdata : ".",
                        ex_s, elapsed_ms);
    }

    ncon_save_snap(con);
    i64 base_off = do_append ? con->doc.total_bytes : 0;
    if (!do_append) con->span_count = 0;

    /* Style the command header line subtly as dim ANSI */
    NoteAnsiCursor dim_ac;
    mem_zero(&dim_ac, sizeof(dim_ac));
    dim_ac.attrs = (u8)NCON_AF_DIM;
    ncon_push_span(con, base_off, base_off + (i64)hlen, &dim_ac);

    Str body_in = (raw_out.len > 0) ? raw_out : STR("(no output)\n");
    Str clean_body = ncon_parse_ansi_stream(sc.arena, body_in, base_off + (i64)hlen, con);
    isize comb_len = hlen + clean_body.len;
    u8 *comb = arena_push_raw(sc.arena, u8, comb_len + 1);
    mem_copy(comb, hdr_b, (usize)hlen);
    if (clean_body.len > 0) mem_copy(comb + hlen, clean_body.data, (usize)clean_body.len);
    comb[comb_len] = 0;
    Str repl = str_make(comb, comb_len);

    i64 end_pos = base_off + (i64)comb_len;
    if (do_append) {
        (void)doc_replace_range(&con->doc, con->doc.total_bytes, con->doc.total_bytes,
                                repl, end_pos, end_pos, 0, now_sec);
    } else {
        (void)doc_replace_range(&con->doc, 0, con->doc.total_bytes,
                                repl, end_pos, end_pos, 0, now_sec);
    }
    ncon_save_snap(con);

    if (auto_open) {
        con->open = 1;
        /* Never steal focus from the editor on auto-open */
        if (app->focus == FOCUS_SEARCH_PANEL) app->focus = FOCUS_EDITOR;
        app->show_search_panel = 0;
    }
    con->scroll_to_end = 1;
    con->scroll_x = 0;
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
    scratch_end(sc);
}

/* ---- Console Layout, Wrap-Prefix Cache, Hit-Testing & Keyboard Editing ---- */

static void ncon_sync_wrap_cache(NoteConsoleState *con, i32 fpx, i32 wrap_w) {
    i64 tot64 = doc_total_lines(&con->doc);
    i32 tot = (i32)i64_clamp(1, tot64, (i64)I32_MAX);
    if (!con->word_wrap) {
        con->wrap_total = tot;
        con->wrap_on = 0;
        con->wrap_gen = con->doc.edit_gen;
        return;
    }
    i32 eff_w = i32_max(NCON_MIN_WRAP_W, wrap_w);
    if (con->wrap_on && con->wrap_prefix && con->wrap_lines == tot &&
        con->wrap_gen == con->doc.edit_gen && con->wrap_fpx == fpx && con->wrap_w == eff_w) {
        return;
    }
    if (tot + 1 > con->wrap_cap) {
        i32 ncap = i32_max(tot + 1, con->wrap_cap > 0 ? con->wrap_cap * 2 : NCON_SNAP_INIT_CAP);
        i32 *np = (i32 *)os_mem_alloc((usize)ncap * sizeof(i32));
        if (!np) {
            con->wrap_total = tot;
            return;
        }
        os_mem_free(con->wrap_prefix);
        con->wrap_prefix = np;
        con->wrap_cap = ncap;
    }
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(sc.arena, u8, NOTE_LINE_READ_CAP);
    NoteWrapSeg *segs = arena_push_raw(sc.arena, NoteWrapSeg, NOTE_WRAP_MAX_SEGS);
    i32 sum = 0;
    for (i32 ln = 0; ln < tot; ++ln) {
        con->wrap_prefix[ln] = sum;
        i64 got = doc_read_line(&con->doc, (i64)ln, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        i32 nseg = (got > 0) ? note_wrap_line(str_make(lbuf, (isize)got), OS_FONT_MONO, fpx,
                                              NCON_TAB_W, eff_w, segs, NOTE_WRAP_MAX_SEGS)
                             : 1;
        sum += i32_max(1, nseg);
    }
    con->wrap_prefix[tot] = sum;
    con->wrap_lines = tot;
    con->wrap_total = i32_max(1, sum);
    con->wrap_gen = con->doc.edit_gen;
    con->wrap_fpx = fpx;
    con->wrap_w = eff_w;
    con->wrap_on = 1;
    scratch_end(sc);
}

static i32 ncon_total_vis_rows(NoteConsoleState *con, i32 fpx, i32 wrap_w) {
    ncon_sync_wrap_cache(con, fpx, wrap_w);
    return i32_max(1, con->wrap_total);
}

static i64 ncon_line_for_vrow(const NoteConsoleState *con, i32 vrow, i32 *out_vrow_start) {
    if (!con->word_wrap || !con->wrap_prefix || con->wrap_lines <= 0) {
        i64 ln = i64_clamp(0, (i64)vrow, i64_max(0, doc_total_lines(&con->doc) - 1));
        if (out_vrow_start) *out_vrow_start = (i32)ln;
        return ln;
    }
    i32 lo = 0;
    i32 hi = con->wrap_lines - 1;
    while (lo < hi) {
        i32 mid = lo + (hi - lo + 1) / 2;
        if (con->wrap_prefix[mid] <= vrow) lo = mid;
        else hi = mid - 1;
    }
    if (out_vrow_start) *out_vrow_start = con->wrap_prefix[lo];
    return (i64)lo;
}

static i32 ncon_cursor_vis_row(NoteConsoleState *con, i32 fpx, i32 wrap_w) {
    i64 cur_ln = doc_line_from_offset(&con->doc, con->doc.cursor);
    if (!con->word_wrap) return (i32)i64_max(0, cur_ln);
    ncon_sync_wrap_cache(con, fpx, wrap_w);
    i32 r = (con->wrap_prefix && cur_ln >= 0 && cur_ln < (i64)con->wrap_lines)
                ? con->wrap_prefix[(i32)cur_ln]
                : (i32)i64_max(0, cur_ln);
    ArenaTemp sc = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(sc.arena, u8, NOTE_LINE_READ_CAP);
    NoteWrapSeg *segs = arena_push_raw(sc.arena, NoteWrapSeg, NOTE_WRAP_MAX_SEGS);
    i64 ls = 0;
    i64 got = doc_read_line(&con->doc, cur_ln, lbuf, NOTE_LINE_READ_CAP, &ls, 0);
    i32 nseg = i32_max(1, note_wrap_line(str_make(lbuf, (isize)got), OS_FONT_MONO, fpx, NCON_TAB_W,
                                         i32_max(NCON_MIN_WRAP_W, wrap_w), segs, NOTE_WRAP_MAX_SEGS));
    i32 rel = (i32)i64_clamp(0, con->doc.cursor - ls, got);
    for (i32 si = 0; si < nseg; ++si) {
        if (rel >= segs[si].start && (rel < segs[si].end || si == nseg - 1)) {
            r += si;
            break;
        }
    }
    scratch_end(sc);
    return r;
}

static void ncon_copy_to_clipboard(const NoteConsoleState *con, b32 all_text) {
    if (!con || con->doc.total_bytes <= 0) return;
    i64 lo = 0;
    i64 hi = con->doc.total_bytes;
    if (!all_text) {
        if (!doc_sel_range(&con->doc, &lo, &hi)) {
            i64 ln = doc_line_from_offset(&con->doc, con->doc.cursor);
            i64 le = 0;
            doc_line_bounds(&con->doc, ln, &lo, &le, &hi);
        }
    }
    if (hi <= lo) return;
    i64 len = hi - lo;
    u8 *tmp = (u8 *)os_mem_alloc((usize)len);
    if (!tmp) return;
    i64 got = doc_read_bytes(&con->doc, lo, tmp, len);
    os_clipboard_set(str_make(tmp, (isize)got));
    os_mem_free(tmp);
}

b32 note_console_handle_input(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw) {
    NoteConsoleState *con = ncon_get(app);
    if (!con || !con->open || app->focus != FOCUS_CONSOLE || !inp) return 0;
    NoteConUxState *ux = ncon_ux_get(con, 1);

    for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 ctrl = (m & OS_MOD_CTRL) != 0u;
        b32 shift = (m & OS_MOD_SHIFT) != 0u;
        b32 alt = (m & OS_MOD_ALT) != 0u;
        if (ctrl && !shift && !alt && k == OS_KEY_F && ux) {
            if (!ux->find_open) {
                ux->find_open = 1;
                ux->find_focused = 1;
                textbox_select_all(&ux->find_box);
                (void)ncon_find_step(con, ux, 0);
            } else if (!ux->find_focused) {
                ux->find_focused = 1;
                textbox_select_all(&ux->find_box);
            } else {
                ux->find_open = 0;
                ux->find_focused = 0;
            }
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        if (k == OS_KEY_ESCAPE && !ctrl && !alt) {
            if (ux && ux->find_open) {
                ux->find_open = 0;
                ux->find_focused = 0;
            } else {
                doc_clear_sel(&con->doc);
                app->focus = FOCUS_EDITOR;
                app->fast_paint.valid = 0;
            }
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        if (k == OS_KEY_F3 && !ctrl && !alt && ux && ux->find_open) {
            (void)ncon_find_step(con, ux, shift ? -1 : 1);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
    }

    if (ux && ux->find_open && ux->find_focused) {
        b32 submit = 0;
        b32 ch = textbox_handle_input(&ux->find_box, inp, &app->frame, &submit);
        if (ch) (void)ncon_find_step(con, ux, 0);
        if (submit) {
            b32 back = 0;
            for (isize i = 0; i < inp->key_count; ++i) {
                if (inp->keys[i].key == OS_KEY_RETURN && (inp->keys[i].mods & OS_MOD_SHIFT) != 0u) back = 1;
            }
            (void)ncon_find_step(con, ux, back ? -1 : 1);
        }
        if ((ch || submit) && out_redraw) *out_redraw = 1;
        return 1;
    }

    b32 edited = 0;
    b32 moved = 0;
    i64 pre_bytes = con->doc.total_bytes;
    i64 pre_edit_lo = con->doc.cursor;
    i64 slo = 0;
    i64 shi = 0;
    if (doc_sel_range(&con->doc, &slo, &shi)) pre_edit_lo = slo;

    if (inp->text_len > 0) {
        Str typed = str_make(inp->text_utf8, inp->text_len);
        if (doc_insert_text(&con->doc, typed, now_sec, 1)) {
            ncon_adjust_spans(con, pre_edit_lo, con->doc.total_bytes - pre_bytes);
            edited = 1;
        }
    }

    i32 lh = editor_line_height(app);
    i32 page_rows = i32_max(NCON_PAGE_MIN_ROWS, (con->last_view_h > 0 ? con->last_view_h : lh * NCON_PAGE_MIN_ROWS) / lh - 1);

    for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 ctrl = (m & OS_MOD_CTRL) != 0u, shift = (m & OS_MOD_SHIFT) != 0u, alt = (m & OS_MOD_ALT) != 0u;
        i64 b0 = con->doc.total_bytes, p0 = doc_sel_range(&con->doc, &slo, &shi) ? slo : con->doc.cursor;
        if (ctrl && k == OS_KEY_A) {
            doc_select_all(&con->doc);
            moved = 1;
        } else if (ctrl && k == OS_KEY_C) ncon_copy_to_clipboard(con, 0);
        else if (ctrl && k == OS_KEY_X) {
            ncon_copy_to_clipboard(con, 0);
            if (doc_sel_range(&con->doc, &slo, &shi) ? doc_backspace(&con->doc, 0, 0, now_sec) : doc_delete_line(&con->doc, now_sec)) {
                ncon_adjust_spans(con, p0, con->doc.total_bytes - b0);
                edited = 1;
            }
        } else if (ctrl && k == OS_KEY_V) {
            Str clip = os_clipboard_get(&app->frame);
            if (clip.len > 0 && doc_paste_text(&con->doc, clip, now_sec)) {
                ncon_adjust_spans(con, p0, con->doc.total_bytes - b0);
                edited = 1;
            }
        } else if (ctrl && !shift && k == OS_KEY_Z && note_doc_undo(&con->doc)) {
            (void)ncon_restore_snap(con);
            edited = 1;
        } else if (((ctrl && k == OS_KEY_Y) || (ctrl && shift && k == OS_KEY_Z)) && note_doc_redo(&con->doc)) {
            (void)ncon_restore_snap(con);
            edited = 1;
        } else if (ctrl && shift && k == OS_KEY_K) {
            i64 ls = 0;
            doc_line_bounds(&con->doc, doc_line_from_offset(&con->doc, con->doc.cursor), &ls, 0, 0);
            if (doc_delete_line(&con->doc, now_sec)) {
                ncon_adjust_spans(con, ls, con->doc.total_bytes - b0);
                edited = 1;
            }
        } else if (k == OS_KEY_RETURN && !alt && doc_insert_newline(&con->doc, 0, now_sec)) {
            ncon_adjust_spans(con, p0, con->doc.total_bytes - b0);
            edited = 1;
        } else if (k == OS_KEY_TAB && !ctrl && !alt && doc_insert_text(&con->doc, STR("    "), now_sec, 0)) {
            ncon_adjust_spans(con, p0, con->doc.total_bytes - b0);
            edited = 1;
        } else if (k == OS_KEY_BACKSPACE && doc_backspace_smart(&con->doc, ctrl && !shift, ctrl && shift, 0, NCON_TAB_W, now_sec)) {
            ncon_adjust_spans(con, con->doc.cursor, con->doc.total_bytes - b0);
            edited = 1;
        } else if (k == OS_KEY_DELETE && doc_delete(&con->doc, ctrl, now_sec)) {
            ncon_adjust_spans(con, p0, con->doc.total_bytes - b0);
            edited = 1;
        } else if (k == OS_KEY_LEFT || k == OS_KEY_RIGHT) {
            b32 rt = (k == OS_KEY_RIGHT) ? 1 : 0;
            i64 dst = (!shift && !ctrl && doc_sel_range(&con->doc, &slo, &shi)) ? (rt ? shi : slo)
                    : (ctrl ? (rt ? doc_word_right(&con->doc, con->doc.cursor) : doc_word_left(&con->doc, con->doc.cursor))
                            : (rt ? doc_step_right(&con->doc, con->doc.cursor) : doc_step_left(&con->doc, con->doc.cursor)));
            doc_move_cursor(&con->doc, dst, shift);
            moved = 1;
        } else if ((k == OS_KEY_UP || k == OS_KEY_DOWN) && !alt) {
            doc_move_vertical_logical(&con->doc, (k == OS_KEY_DOWN) ? 1 : -1, shift);
            moved = 1;
        } else if (k == OS_KEY_HOME || k == OS_KEY_END) {
            if (ctrl) doc_move_cursor(&con->doc, (k == OS_KEY_END) ? con->doc.total_bytes : 0, shift);
            else if (k == OS_KEY_END) doc_move_end(&con->doc, shift);
            else doc_move_home(&con->doc, shift);
            moved = 1;
        } else if (k == OS_KEY_PAGE_UP || k == OS_KEY_PAGE_DOWN) {
            doc_move_vertical_logical(&con->doc, (k == OS_KEY_PAGE_DOWN) ? (i64)page_rows : -(i64)page_rows, shift);
            moved = 1;
        }
    }

    if (edited || moved) {
        if (!edited) note_undo_break_coalesce(&con->doc);
        con->scroll_to_cursor = 1;
        app->caret_blink_epoch = now_sec;
        app->caret_visible = 1;
        app->fast_paint.valid = 0;
        if (out_redraw) *out_redraw = 1;
    }
    return 1;
}

/* ---- ANSI Row Drawing ---- */

static i32 ncon_first_span_ge(const NoteConsoleState *con, i64 off) {
    i32 lo = 0, hi = con->span_count;
    while (lo < hi) {
        i32 mid = lo + (hi - lo) / 2;
        if (con->spans[mid].lo + (i64)con->spans[mid].len <= off) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}
static void ncon_draw_ansi_seg(SwCanvas *c, const ThemePalette *th, const NoteConsoleState *con,
                               Str lstr, i64 line_doc_start, i32 seg_s, i32 seg_e,
                               i32 base_x, i32 row_y, i32 text_dy, i32 lh, i32 fpx, i32 ascent) {
    if (seg_e <= seg_s) return;
    i32 pen_x = base_x, cur = seg_s, sp_i = ncon_first_span_ge(con, line_doc_start + (i64)seg_s);
    while (cur < seg_e) {
        i64 cur_off = line_doc_start + (i64)cur;
        while (sp_i < con->span_count && con->spans[sp_i].lo + (i64)con->spans[sp_i].len <= cur_off) sp_i++;
        i32 next_b = seg_e;
        const NoteAnsiSpan *act = 0;
        if (sp_i < con->span_count) {
            const NoteAnsiSpan *sp = &con->spans[sp_i];
            if (sp->lo > cur_off) {
                i64 lim = sp->lo - line_doc_start;
                if (lim < (i64)next_b) next_b = (i32)lim;
            } else {
                act = sp;
                i64 lim = (sp->lo + (i64)sp->len) - line_doc_start;
                if (lim < (i64)next_b) next_b = (i32)lim;
            }
        }
        if (next_b <= cur) next_b = cur + 1;
        Color fg = th->text, bg_c = th->bg;
        b32 has_bg = 0, has_ul = 0;
        if (act) {
            const NoteAnsiStyle *st = ncon_ansi_style_get(con, act->style_h);
            if ((st->flags & NCON_AF_FG_IDX) != 0u) fg = ncon_palette_color(th, st->fg);
            else if ((st->flags & NCON_AF_FG_RGB) != 0u) fg = ncon_rgb_color(st->fg);
            if ((st->flags & NCON_AF_BOLD) != 0u && (st->flags & NCON_AF_FG_IDX) != 0u && st->fg < NCON_ANSI_BRIGHT_OFF) {
                fg = ncon_palette_color(th, st->fg + NCON_ANSI_BRIGHT_OFF);
            }
            if ((st->flags & NCON_AF_DIM) != 0u) fg = ncon_blend_dim(fg, th->bg);
            if ((st->flags & NCON_AF_BG_IDX) != 0u || (st->flags & NCON_AF_BG_RGB) != 0u) {
                bg_c = ((st->flags & NCON_AF_BG_IDX) != 0u) ? ncon_palette_color(th, st->bg) : ncon_rgb_color(st->bg);
                bg_c.a = (u8)NCON_BG_ALPHA;
                has_bg = 1;
            }
            if ((st->flags & NCON_AF_UL) != 0u) has_ul = 1;
        }
        i32 run_w = (has_bg || has_ul) ? note_measure_span_px(lstr, cur, next_b, pen_x - base_x, OS_FONT_MONO, fpx, NCON_TAB_W) : 0;
        if (has_bg && run_w > 0) draw_rect_fill(c, rect_make(pen_x, row_y, run_w, lh), bg_c);
        i32 tx = pen_x, p = cur;
        while (p < next_b) {
            if (lstr.data[p] == '\t') {
                tx += note_measure_span_px(lstr, p, p + 1, tx - base_x, OS_FONT_MONO, fpx, NCON_TAB_W);
                p++;
                continue;
            }
            i32 ts = p;
            while (p < next_b && lstr.data[p] != '\t') p++;
            i32 pen_26 = tx * (1 << OS_FONT_ADV_SHIFT);
            u32 prev_g = 0u;
            (void)draw_text_pen_26_6(c, OS_FONT_MONO, fpx, &pen_26, &prev_g, row_y + text_dy, str_slice(lstr, ts, p), fg, DECO_NONE, 0, 0u);
            tx = (pen_26 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
        }
        if (has_ul && run_w > 0) draw_rect_fill(c, rect_make(pen_x, row_y + text_dy + ascent + 1, run_w, 1), fg);
        pen_x = (has_bg || has_ul) ? (pen_x + run_w) : tx;
        cur = next_b;
    }
}

/* ---- Dock Header & Full Text Edit Box Rendering ---- */

static b32 ncon_hdr_btn(const UiFrame *f, Rect *io_row, Str lbl, i32 fpx,
                        i32 btn_h, i32 bpad, i32 gap, b32 active, b32 accent) {
    i32 bw = os_text_width(OS_FONT_REGULAR, fpx, lbl) + bpad * 2;
    if (io_row->w < bw + gap) return 0;
    Rect slot = rect_cut_right(io_row, bw);
    (void)rect_cut_right(io_row, gap);
    return ui_button(f, rect_center_y(slot, btn_h), lbl, fpx, 1, active, accent, 0).clicked;
}

static void ncon_draw_header(NoteUi *ui, NoteConsoleState *con, Rect hdr_r) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs), f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_BOLD, f11), fm12 = os_font_metrics(OS_FONT_BOLD, f12);
    i32 pad_x = ui_sc(z, NCON_PAD_X_DP, NCON_PAD_X_MIN), bpad = ui_sc(z, NCON_BTN_PAD_DP, NCON_BTN_PAD_MIN);
    i32 btn_h = ui_sc(z, NCON_HDR_BTN_H_DP, NCON_HDR_BTN_H_MIN);
    note_surface_begin(c, NOTE_WT_DOCK_PANEL, STR("console_hdr"), hdr_r, UI_WF_NONE);
    draw_rect_fill(c, hdr_r, th->bar_bg);
    draw_rect_fill(c, rect_get_top(hdr_r, app->focus == FOCUS_CONSOLE ? NCON_ACCENT_H : 1),
                   app->focus == FOCUS_CONSOLE ? th->accent_bg : th->bar_border);
    draw_rect_fill(c, rect_get_bottom(hdr_r, 1), th->bar_border);
    Rect row = rect_pad_xy(hdr_r, pad_x, 0);
    if (ncon_hdr_btn(&ui->f, &row, STR("\xC3\x97"), f11, btn_h, bpad, NCON_GAP_S, 0, 0)) {
        note_console_set_open(app, 0, 0);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    if (ncon_hdr_btn(&ui->f, &row, STR("Tab"), f11, btn_h, bpad, NCON_GAP_S, 0, 0)) {
        (void)note_tasks_open_output(app);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    b32 has_sel = doc_sel_range(&con->doc, 0, 0);
    Str copy_lbl = has_sel ? STR("Copy") : STR("Copy All");
    i32 copy_bw = os_text_width(OS_FONT_REGULAR, f11, copy_lbl) + bpad * 2;
    if (row.w >= copy_bw + NCON_GAP_S) {
        Rect cslot = rect_center_y(rect_cut_right(&row, copy_bw), btn_h);
        (void)rect_cut_right(&row, NCON_GAP_S);
        UiBtnResult cres = ui_button(&ui->f, cslot, copy_lbl, f11, 1, 0, 0, 0);
        if (cres.hovered) note_chrome_set_tooltip(ui, &app->anchors, cslot, has_sel ? STR("Copy selected console output") : STR("Copy all console output"), 1);
        if (cres.clicked) {
            ncon_copy_to_clipboard(con, !has_sel);
            note_app_set_status(app, has_sel ? "Copied console selection to clipboard" : "Copied console output to clipboard");
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    }
    if (ncon_hdr_btn(&ui->f, &row, STR("Clear"), f11, btn_h, bpad, NCON_GAP_S, 0, 0)) {
        (void)note_console_clear(app, ui->now_sec);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    if (ncon_hdr_btn(&ui->f, &row, STR("Wrap"), f11, btn_h, bpad, NCON_GAP_S, con->word_wrap, 0)) {
        con->word_wrap = !con->word_wrap;
        con->scroll_x = 0;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    if (ncon_hdr_btn(&ui->f, &row, STR("Append"), f11, btn_h, bpad, NCON_GAP_S, con->append_mode, con->append_mode)) {
        con->append_mode = !con->append_mode;
        note_app_set_status(app, con->append_mode ? "Console mode: Append on run" : "Console mode: Replace on run (undoable)");
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    if (ncon_hdr_btn(&ui->f, &row, STR("Re-run"), f11, btn_h, bpad, NCON_GAP_S, 0, 1)) {
        (void)note_tasks_run_active(app, ui->now_sec);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }

    /* Left title + status pill + truncated command */
    Str title = STR("Output");
    i32 tw = os_text_width(OS_FONT_BOLD, f12, title);
    Rect tslot = rect_cut_left(&row, i32_min(tw + NCON_GAP_S, row.w));
    draw_text(c, OS_FONT_BOLD, f12, tslot.x, tslot.y + (tslot.h - fm12.line_height) / 2, title, th->text);
    (void)rect_cut_left(&row, NCON_GAP_S);

    if (con->has_run && row.w > NCON_CMD_MIN_W) {
        Str pill_s = STR_EMPTY;
        Color pcol = th->success_fg;
        if (con->last_timed_out) {
            pill_s = str_fmt(&app->frame, "Timeout \xC2\xB7 %d ms", con->last_elapsed_ms);
            pcol = th->danger_fg;
        } else if (con->last_diag_count > 0) {
            pill_s = str_fmt(&app->frame, "Exit %d \xC2\xB7 %d %s",
                             con->last_exit_code, con->last_diag_count,
                             con->last_diag_count == 1 ? "diag" : "diags");
            pcol = th->danger_fg;
        } else if (con->last_exit_code == 0) {
            pill_s = str_fmt(&app->frame, "Exit 0 \xC2\xB7 %d ms", con->last_elapsed_ms);
            pcol = th->success_fg;
        } else {
            pill_s = str_fmt(&app->frame, "Exit %d \xC2\xB7 %d ms", con->last_exit_code, con->last_elapsed_ms);
            pcol = th->danger_fg;
        }
        i32 pw = os_text_width(OS_FONT_BOLD, f11, pill_s) + NCON_PILL_PAD_X * 2;
        if (row.w >= pw) {
            Rect pslot = rect_cut_left(&row, pw);
            Rect pr = rect_center_y(pslot, i32_max(NCON_PILL_MIN_H, fm11.line_height + 2));
            draw_rect_fill(c, pr, rgba(pcol.r, pcol.g, pcol.b, NCON_PILL_BG_A));
            draw_rect_outline(c, pr, pcol, 1);
            draw_text(c, OS_FONT_BOLD, f11, pr.x + NCON_PILL_PAD_X,
                      pr.y + (pr.h - fm11.line_height) / 2, pill_s, pcol);
            (void)rect_cut_left(&row, NCON_GAP_S * 2);
        }
    }

    if (con->last_cmd[0] && row.w > NCON_CMD_MIN_W) {
        Str cmd_s = str_fmt(&app->frame, "$ %s", con->last_cmd);
        canvas_push_clip(c, row);
        draw_text(c, OS_FONT_MONO, f11, row.x, row.y + (row.h - fm11.line_height) / 2, cmd_s, th->muted_text);
        canvas_pop_clip(c);
    }
    note_surface_end(c);
}

static i64 ncon_hit_offset(const NoteConVisRow *rows, const Str *lines, i32 rcnt,
                           i32 mx, i32 my, i32 base_x, i32 lh, i32 fpx) {
    if (rcnt <= 0) return 0;
    i32 idx = rcnt - 1;
    if (my < rows[0].y) {
        idx = 0;
    } else {
        for (i32 i = 0; i < rcnt; ++i) {
            if (my >= rows[i].y && my < rows[i].y + lh) {
                idx = i;
                break;
            }
        }
    }
    const NoteConVisRow *vr = &rows[idx];
    i32 rel_x = i32_max(0, mx - base_x);
    i32 bcol = (i32)note_byte_from_x_px(lines[idx], vr->seg_start, vr->seg_end,
                                        rel_x, OS_FONT_MONO, fpx, NCON_TAB_W);
    return vr->line_doc_start + (i64)bcol;
}

static void note_console_draw(NoteUi *ui, Rect dock_r) {
    if (!ui || !ui->app || !ui->f.c || !ui->f.inp) return;
    NoteApp *app = ui->app;
    NoteConsoleState *con = ncon_ensure(app);
    if (!con || !con->open) return;
    PROF_BEGIN("note_console_draw");

    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 hdr_h = ui_sc(z, NCON_HDR_H_DP, NCON_HDR_MIN_H);
    if (dock_r.h <= hdr_h + NCON_PAD_Y_MIN * 2) {
        PROF_END();
        return;
    }

    Rect hdr_r = rect_cut_top(&dock_r, hdr_h);
    ncon_draw_header(ui, con, hdr_r);

    NoteConUxState *ux = ncon_ux_get(con, 1);
    if (ux && ux->find_open && dock_r.h > hdr_h + NCON_PAD_Y_MIN * 2) {
        Rect find_r = rect_cut_top(&dock_r, hdr_h);
        u64 fh = hash64_str(textbox_str(&ux->find_box)) ^ con->doc.edit_gen ^ (u64)con->doc.total_bytes;
        if (fh != ux->find_hash) (void)ncon_find_step(con, ux, 0);
        i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
        i32 fpad = ui_sc(z, NCON_PAD_X_DP, NCON_PAD_X_MIN);
        i32 bpad = ui_sc(z, NCON_BTN_PAD_DP, NCON_BTN_PAD_MIN);
        i32 btn_h = ui_sc(z, NCON_HDR_BTN_H_DP, NCON_HDR_BTN_H_MIN);
        note_surface_begin(c, NOTE_WT_DOCK_PANEL, STR("console_find"), find_r, UI_WF_NONE);
        draw_rect_fill(c, find_r, th->bar_bg);
        draw_rect_fill(c, rect_get_bottom(find_r, 1), th->bar_border);
        Rect frow = rect_pad_xy(rect_make(find_r.x, find_r.y, find_r.w, i32_max(1, find_r.h - 1)), fpad, 2);
        if (ncon_hdr_btn(&ui->f, &frow, STR("\xC3\x97"), f11, btn_h, bpad, NCON_GAP_S, 0, 0)) {
            ux->find_open = 0;
            ux->find_focused = 0;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
        i32 tb_w = i32_clamp(NCON_FIND_TB_MIN_W, ui_sc(z, NCON_FIND_TB_W_DP, NCON_FIND_TB_MIN_W),
                             i32_min(NCON_FIND_TB_MAX_W, i32_max(NCON_FIND_TB_MIN_W, frow.w / 2)));
        if (frow.w >= tb_w) {
            if (ui_textbox(&ui->f, rect_cut_left(&frow, tb_w), &ux->find_box, STR("Find in output\xE2\x80\xA6"),
                           ux->find_focused && app->focus == FOCUS_CONSOLE)) {
                app->focus = FOCUS_CONSOLE;
                ux->find_focused = 1;
                app->anchors.textbox_clicked = 1;
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
            (void)rect_cut_left(&frow, NCON_GAP_S);
        }
        i32 pw = os_text_width(OS_FONT_REGULAR, f11, STR("Prev")) + bpad * 2;
        if (frow.w >= pw && ui_button(&ui->f, rect_center_y(rect_cut_left(&frow, pw), btn_h), STR("Prev"), f11, ux->match_count > 0, 0, 0, 0).clicked) {
            (void)ncon_find_step(con, ux, -1);
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
        (void)rect_cut_left(&frow, NCON_GAP_S);
        i32 nw = os_text_width(OS_FONT_REGULAR, f11, STR("Next")) + bpad * 2;
        if (frow.w >= nw && ui_button(&ui->f, rect_center_y(rect_cut_left(&frow, nw), btn_h), STR("Next"), f11, ux->match_count > 0, 0, 0, 0).clicked) {
            (void)ncon_find_step(con, ux, 1);
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
        (void)rect_cut_left(&frow, NCON_GAP_S);
        if (ux->find_box.len > 0 && frow.w > fpad * 2) {
            char mb[NCON_FIND_BADGE_N];
            cstr_fmt(mb, (isize)sizeof(mb), "%d %s", ux->match_count, ux->match_count == 1 ? "match" : "matches");
            OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
            canvas_push_clip(c, frow);
            draw_text(c, OS_FONT_REGULAR, f11, frow.x, frow.y + (frow.h - fm11.line_height) / 2,
                      str_from_cstr(mb), ux->match_count > 0 ? th->muted_text : th->danger_fg);
            canvas_pop_clip(c);
        }
        note_surface_end(c);
    }

    i32 sb_w = ui_sc(z, app->tw.sbar_w, NCON_SB_MIN_W);
    Rect body_r = dock_r, sb_r = rect_cut_right(&body_r, sb_w);
    b32 show_hbar = (!con->word_wrap && ux && body_r.h > sb_w * 2 && (con->scroll_x > 0 || ux->max_line_px > body_r.w)) ? 1 : 0;
    Rect hbar_r = show_hbar ? rect_cut_bottom(&body_r, sb_w) : rect_make(0, 0, 0, 0);
    if (show_hbar) sb_r.h = i32_max(0, sb_r.h - sb_w);
    f32 dpi = editor_dpi(app);
    i32 fpx = editor_font_px(app), lh = editor_line_height(app);
    OS_FontMetrics fm = os_font_metrics(OS_FONT_MONO, fpx);
    i32 pad_x = ui_sc(z, NCON_PAD_X_DP, NCON_PAD_X_MIN), pad_y = ui_sc(z, NCON_PAD_Y_DP, NCON_PAD_Y_MIN);
    i32 text_dy = (lh - fm.line_height) / 2;
    Rect text_r = rect_pad_xy(body_r, pad_x, pad_y);
    i32 wrap_w = i32_max(NCON_MIN_WRAP_W, text_r.w);
    con->last_view_h = i32_max(lh, text_r.h);
    con->last_wrap_w = wrap_w;
    i32 tot_rows = ncon_total_vis_rows(con, fpx, wrap_w);
    f32 content_h = (f32)(tot_rows * lh) + (f32)(pad_y * 2), view_h = (f32)i32_max(1, body_r.h);
    f32 max_scroll = f32_max(0.0f, content_h - view_h);
    if (con->scroll_to_end) {
        con->scroll.target_y = con->scroll.cur_y = max_scroll;
        con->scroll_to_end = con->scroll_to_cursor = 0;
    } else if (con->scroll_to_cursor) {
        f32 cy0 = (f32)(ncon_cursor_vis_row(con, fpx, wrap_w) * lh), cy1 = cy0 + (f32)lh;
        if (cy0 < con->scroll.cur_y) con->scroll.cur_y = cy0;
        else if (cy1 > con->scroll.cur_y + (f32)text_r.h) con->scroll.cur_y = cy1 - (f32)text_r.h;
        con->scroll.target_y = con->scroll.cur_y = f32_clamp(0.0f, con->scroll.cur_y, max_scroll);
        con->scroll_to_cursor = 0;
    }
    b32 hot = note_editor_canvas_begin(c, inp, ui->f.allow_input && !con->scroll.dragging_bar && !(ux && ux->dragging_hbar), body_r);
    if (hot && ui->f.cursor) *ui->f.cursor = OS_CURSOR_IBEAM;
    if (hot && ui_wheel_has_y(inp)) {
        if ((inp->mods & OS_MOD_SHIFT) != 0u && !con->word_wrap) {
            con->scroll_x = i32_max(0, con->scroll_x + (i32)(-inp->scroll_y * (f32)NCON_HSCROLL_STEP));
        } else {
            f32 step_px = inp->scroll_is_smooth ? (inp->scroll_y * (f32)lh) : (inp->scroll_y * (f32)(lh * NCON_WHEEL_ROWS));
            con->scroll.target_y = con->scroll.cur_y = f32_clamp(0.0f, con->scroll.target_y - step_px, max_scroll);
        }
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    con->scroll.cur_y = f32_clamp(0.0f, con->scroll.cur_y, max_scroll);
    con->scroll.target_y = f32_clamp(0.0f, con->scroll.target_y, max_scroll);
    NoteConVisRow *rows = arena_push_raw(&app->frame, NoteConVisRow, NCON_MAX_VIS_ROWS);
    Str *row_lines = arena_push_raw(&app->frame, Str, NCON_MAX_VIS_ROWS);
    i32 rcnt = 0, first_vrow = i32_max(0, (i32)(con->scroll.cur_y / (f32)lh)), cur_vrow = 0;
    i32 y_off = (i32)con->scroll.cur_y - first_vrow * lh, draw_y = text_r.y - y_off;
    i64 tot_lines = doc_total_lines(&con->doc), start_ln = ncon_line_for_vrow(con, first_vrow, &cur_vrow);
    NoteWrapSeg *segs = arena_push_raw(&app->frame, NoteWrapSeg, NOTE_WRAP_MAX_SEGS);
    ArenaTemp lsc = scratch_begin(0, 0);
    u8 *tmp_lbuf = arena_push_raw(lsc.arena, u8, NOTE_LINE_READ_CAP);
    for (i64 ln = start_ln; ln < tot_lines && rcnt < NCON_MAX_VIS_ROWS && draw_y < text_r.y + text_r.h; ++ln) {
        i64 lstart = 0, got = doc_read_line(&con->doc, ln, tmp_lbuf, NOTE_LINE_READ_CAP, &lstart, 0);
        Str tmp_str = str_make(tmp_lbuf, (isize)got);
        i32 nseg = con->word_wrap ? i32_max(1, note_wrap_line(tmp_str, OS_FONT_MONO, fpx, NCON_TAB_W, wrap_w, segs, NOTE_WRAP_MAX_SEGS)) : 1;
        if (!con->word_wrap) segs[0] = (NoteWrapSeg){ 0, (i32)tmp_str.len, 0 };
        if (cur_vrow + nseg <= first_vrow) {
            cur_vrow += nseg;
            continue;
        }
        u8 *fbuf = arena_push_raw(&app->frame, u8, (isize)got + 1);
        if (got > 0) mem_copy(fbuf, tmp_lbuf, (usize)got);
        fbuf[got] = 0;
        Str lstr = str_make(fbuf, (isize)got);
        for (i32 si = 0; si < nseg && rcnt < NCON_MAX_VIS_ROWS && draw_y < text_r.y + text_r.h; ++si) {
            if (cur_vrow < first_vrow) {
                cur_vrow++;
                continue;
            }
            rows[rcnt] = (NoteConVisRow){ ln, lstart, segs[si].start, segs[si].end, draw_y, (si == nseg - 1) ? 1 : 0 };
            row_lines[rcnt++] = lstr;
            cur_vrow++;
            draw_y += lh;
        }
    }
    scratch_end(lsc);

    i32 base_x = text_r.x - (con->word_wrap ? 0 : con->scroll_x);

    /* Ctrl+Click file:line:col links inside console output */
    b32 link_clicked = 0;
    NoteLinkSpan hl_link = {0};
    i64 hl_link_ln = IDX_NONE;
    if (hot && !con->selecting && rcnt > 0 && ui_region_contains(text_r, inp->mouse_x, inp->mouse_y)) {
        for (i32 ri = 0; ri < rcnt; ++ri) {
            if (inp->mouse_y < rows[ri].y || inp->mouse_y >= rows[ri].y + lh) continue;
            i32 rel_x = inp->mouse_x - base_x;
            i32 seg_w = note_measure_span_px(row_lines[ri], rows[ri].seg_start, rows[ri].seg_end,
                                             0, OS_FONT_MONO, fpx, NCON_TAB_W);
            if (rel_x >= 0 && rel_x < seg_w) {
                i32 bcol = (i32)note_byte_from_x_px(row_lines[ri], rows[ri].seg_start, rows[ri].seg_end,
                                                    rel_x, OS_FONT_MONO, fpx, NCON_TAB_W);
                NoteLinkSpan sp;
                NoteTab *ref_tab = note_app_active_tab(app);
                if (nlk_find_confirmed_at_col(app, ref_tab, ui->now_sec, row_lines[ri],
                                              rows[ri].seg_start, rows[ri].seg_end, bcol, &sp)) {
                    if ((inp->mods & OS_MOD_CTRL) != 0u) {
                        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
                        hl_link = sp;
                        hl_link_ln = rows[ri].line_idx;
                        if (inp->btn_pressed[OS_MBTN_LEFT]) {
                            app->focus = FOCUS_EDITOR;
                            (void)note_links_open_target(app, ref_tab, sp.target);
                            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
                            link_clicked = 1;
                        }
                    }
                }
            }
            break;
        }
    }

    /* Mouse click / double-click / triple-click / drag selection */
    if (hot && !link_clicked && inp->btn_pressed[OS_MBTN_LEFT]) {
        note_app_close_popover(app, 1);
        app->focus = FOCUS_CONSOLE;
        if (ux) ux->find_focused = 0;
        app->caret_blink_epoch = ui->now_sec;
        app->caret_visible = 1;
        note_undo_break_coalesce(&con->doc);
        i64 hit = ncon_hit_offset(rows, row_lines, rcnt, inp->mouse_x, inp->mouse_y, base_x, lh, fpx);
        b32 near_prev = (i32_abs(inp->mouse_x - con->last_click_x) <= NCON_DBLCLK_DIST &&
                         i32_abs(inp->mouse_y - con->last_click_y) <= NCON_DBLCLK_DIST &&
                         (ui->now_sec - con->last_click_sec) <= NCON_DBLCLK_SEC) ? 1 : 0;
        con->click_count = near_prev ? ((con->click_count % NCON_CLICK_LINE) + 1) : 1;
        con->last_click_sec = ui->now_sec;
        con->last_click_x = inp->mouse_x;
        con->last_click_y = inp->mouse_y;

        if ((inp->mods & OS_MOD_SHIFT) != 0u) {
            doc_move_cursor(&con->doc, hit, 1);
        } else if (con->click_count == NCON_CLICK_WORD) {
            i64 wlo = 0;
            i64 whi = 0;
            doc_expand_word_at(&con->doc, hit, &wlo, &whi);
            con->doc.sel_anchor = wlo;
            con->doc.cursor = whi;
            con->doc.has_sel = (whi > wlo) ? 1 : 0;
        } else if (con->click_count == NCON_CLICK_LINE) {
            doc_move_cursor(&con->doc, hit, 0);
            doc_select_line(&con->doc);
        } else {
            doc_move_cursor(&con->doc, hit, 0);
            con->selecting = 1;
        }
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    if (con->selecting) {
        if (inp->btn_down[OS_MBTN_LEFT] && rcnt > 0) {
            i64 drag_off = ncon_hit_offset(rows, row_lines, rcnt, inp->mouse_x, inp->mouse_y, base_x, lh, fpx);
            if (drag_off != con->doc.cursor) {
                doc_move_cursor(&con->doc, drag_off, 1);
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        } else {
            con->selecting = 0;
        }
    }

    /* Paint body background, selection, ANSI text & caret */
    draw_rect_fill(c, body_r, th->bg);
    canvas_push_clip(c, text_r);
    i64 cur_ln = doc_line_from_offset(&con->doc, con->doc.cursor);
    i64 sel_lo = 0;
    i64 sel_hi = 0;
    b32 has_sel = doc_sel_range(&con->doc, &sel_lo, &sel_hi);
    i32 caret_w = ui_sc(dpi, (f32)NE_CARET_W_MIN, NE_CARET_W_MIN);

    if (con->doc.total_bytes == 0) {
        draw_text(c, OS_FONT_MONO, fpx, text_r.x, text_r.y + text_dy,
                  STR("No output yet. Press Ctrl+F5 or Shift+F5 to run a file task (or type notes here)."), th->muted_text);
    }

    i32 vis_max_px = 0;
    for (i32 ri = 0; ri < rcnt; ++ri) {
        const NoteConVisRow *vr = &rows[ri];
        Str lstr = row_lines[ri];
        if (!con->word_wrap) {
            i32 lw = note_measure_span_px(lstr, vr->seg_start, vr->seg_end, 0, OS_FONT_MONO, fpx, NCON_TAB_W) + pad_x * 2;
            if (lw > vis_max_px) vis_max_px = lw;
        }
        if (app->focus == FOCUS_CONSOLE && vr->line_idx == cur_ln) {
            draw_rect_fill(c, rect_make(text_r.x, vr->y, text_r.w, lh), th->cur_line_bg);
        }
        if (has_sel) {
            i64 seg_lo = vr->line_doc_start + (i64)vr->seg_start;
            i64 seg_hi = vr->line_doc_start + (i64)vr->seg_end;
            i64 ov_lo = i64_max(sel_lo, seg_lo);
            i64 ov_hi = i64_min(sel_hi, seg_hi);
            b32 nl_sel = (vr->is_last_subrow && sel_lo <= seg_hi && sel_hi > seg_hi) ? 1 : 0;
            if (ov_hi > ov_lo || nl_sel) {
                i32 sx0 = base_x + note_measure_span_px(lstr, vr->seg_start, (i32)(ov_lo - vr->line_doc_start),
                                                        0, OS_FONT_MONO, fpx, NCON_TAB_W);
                i32 sx1 = base_x + note_measure_span_px(lstr, vr->seg_start, (i32)(i64_max(ov_lo, ov_hi) - vr->line_doc_start),
                                                        0, OS_FONT_MONO, fpx, NCON_TAB_W);
                if (nl_sel) sx1 += NE_SEL_EOL_MIN_W;
                if (sx1 > sx0) draw_rect_fill(c, rect_make(sx0, vr->y, sx1 - sx0, lh), th->sel_bg);
            }
        }
        ncon_draw_ansi_seg(c, th, con, lstr, vr->line_doc_start, vr->seg_start, vr->seg_end,
                           base_x, vr->y, text_dy, lh, fpx, fm.ascent);
        if (hl_link_ln == vr->line_idx) {
            i32 vs = i32_clamp(vr->seg_start, hl_link.byte_s, vr->seg_end);
            i32 ve = i32_clamp(vs, hl_link.byte_e, vr->seg_end);
            if (ve > vs) {
                i32 lx0 = base_x + note_measure_span_px(lstr, vr->seg_start, vs, 0, OS_FONT_MONO, fpx, NCON_TAB_W);
                i32 lx1 = base_x + note_measure_span_px(lstr, vr->seg_start, ve, 0, OS_FONT_MONO, fpx, NCON_TAB_W);
                draw_rect_fill(c, rect_make(lx0, vr->y + lh - 2, lx1 - lx0, 1), th->accent_bg);
            }
        }
        if (app->focus == FOCUS_CONSOLE && app->caret_visible && vr->line_idx == cur_ln) {
            i32 rel_c = (i32)(con->doc.cursor - vr->line_doc_start);
            if (rel_c >= vr->seg_start && (rel_c < vr->seg_end || vr->is_last_subrow)) {
                i32 cx = base_x + note_measure_span_px(lstr, vr->seg_start, i32_min(rel_c, vr->seg_end),
                                                       0, OS_FONT_MONO, fpx, NCON_TAB_W);
                draw_rect_fill(c, rect_make(cx, vr->y + 1, caret_w, i32_max(NE_CARET_MIN_H, lh - 2)), th->caret);
            }
        }
    }
    canvas_pop_clip(c);
    note_editor_canvas_end(c);

    if (ux && !con->word_wrap) {
        ux->max_line_px = ux->dragging_hbar ? i32_max(ux->max_line_px, vis_max_px) : vis_max_px;
        if (show_hbar) {
            i32 eff_tot = i32_max(ux->max_line_px, con->scroll_x + body_r.w);
            i32 max_sx = i32_max(0, eff_tot - body_r.w);
            b32 hdrag = 0;
            f64 hfrac = 0.0;
            note_tbl_draw_sbar(ui, hbar_r, 1, 0, (f64)i32_max(1, body_r.w) / (f64)i32_max(1, eff_tot),
                               max_sx > 0 ? ((f64)con->scroll_x / (f64)max_sx) : 0.0,
                               max_sx > 0, &ux->dragging_hbar, &ux->hbar_grab_x, &hdrag, &hfrac);
            if (hdrag) {
                con->scroll_x = i32_clamp(0, (i32)(hfrac * (f64)max_sx + NCON_HBAR_HALF), max_sx);
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        } else {
            ux->dragging_hbar = 0;
            if (ux->max_line_px > body_r.w && ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    } else if (ux) {
        ux->dragging_hbar = 0;
        ux->max_line_px = 0;
    }
    if (sb_r.w > 0) {
        draw_rect_fill(c, sb_r, th->scroll_track);
        if (max_scroll > 0.5f) ui_scrollbar(&ui->f, sb_r, content_h, view_h, &con->scroll);
    }
    PROF_END();
}

b32 note_console_ux_query_find(const NoteApp *app, b32 *out_open, b32 *out_focused,
                               i32 *out_matches, i64 *out_lo, i64 *out_hi) {
    const NoteConsoleState *con = ncon_get(app);
    const NoteConUxState *ux = ncon_ux_get(con, 0);
    if (!con || !ux) return 0;
    if (out_open) *out_open = ux->find_open;
    if (out_focused) *out_focused = ux->find_focused;
    if (out_matches) *out_matches = ux->match_count;
    if (out_lo) *out_lo = ux->match_lo;
    if (out_hi) *out_hi = ux->match_hi;
    return 1;
}
