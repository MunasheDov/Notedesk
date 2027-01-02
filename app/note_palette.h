#pragma once

/*
 * app/note_palette.h — Ctrl+P Fuzzy Command Palette Modal (Pure C11).
 * Included by app/note_popovers.c after app/note_commands.h.
 * Zero libc headers, zero OS headers, Win64 <=4 KiB stack safe.
 */

enum {
    PAL_MIN_W            = 300,
    PAL_MIN_H            = 120,
    PAL_PAD_MIN          = 6,
    PAL_SEARCH_MIN_H     = 22,
    PAL_HINT_MIN_H       = 14,
    PAL_GAP_MIN          = 5,
    PAL_ROW_MIN_H        = 20,
    PAL_TOP_MIN          = 18,
    PAL_MIN_VIS_ROWS     = 3,
    PAL_MAX_VIS_ROWS     = 11,
    PAL_SCORE_NO_MATCH   = -1,
    PAL_SCORE_CHAR       = 10,
    PAL_SCORE_PREFIX     = 30,
    PAL_SCORE_LABEL_BEG  = 35,
    PAL_SCORE_BOUNDARY   = 24,
    PAL_SCORE_CASE       = 2,
    PAL_SCORE_CONTIG     = 18,
    PAL_SCORE_RUN_STEP   = 4,
    PAL_SCORE_GAP_CAP    = 12,
};

static const f32 PAL_W_DP       = 540.0f;
static const f32 PAL_MAX_H_DP   = 380.0f;
static const f32 PAL_PAD_DP     = 10.0f;
static const f32 PAL_SEARCH_DP  = 28.0f;
static const f32 PAL_HINT_DP    = 16.0f;
static const f32 PAL_GAP_DP     = 8.0f;
static const f32 PAL_ROW_H_DP   = 25.0f;
static const f32 PAL_TOP_DP     = 48.0f;

typedef struct {
    i32 cmd_idx;
    i32 score;
} NotePaletteMatch;

static b32 note_palette_is_boundary(u8 prev_ch) {
    return prev_ch == ' ' || prev_ch == ':' || prev_ch == '/' ||
           prev_ch == '-' || prev_ch == '_' || prev_ch == '+' ||
           prev_ch == '(' || prev_ch == '[';
}

static i32 note_palette_score_from(Str q, Str hay, isize first_q, isize start_hi) {
    i32 score = 0;
    isize hi = start_hi;
    isize prev_hi = IDX_NONE;
    i32 run = 0;

    for (isize qi = first_q; qi < q.len; ++qi) {
        u8 raw_q = q.data[qi];
        if (raw_q == ' ' || raw_q == '\t') {
            run = 0;
            continue;
        }
        u8 lq = ascii_lower(raw_q);
        isize found = IDX_NONE;
        for (isize j = hi; j < hay.len; ++j) {
            if (ascii_lower(hay.data[j]) == lq) {
                found = j;
                break;
            }
        }
        if (found < 0) return PAL_SCORE_NO_MATCH;

        score += PAL_SCORE_CHAR;
        if (hay.data[found] == raw_q) score += PAL_SCORE_CASE;

        if (found == 0) {
            score += PAL_SCORE_PREFIX;
        } else {
            if (note_palette_is_boundary(hay.data[found - 1])) {
                score += PAL_SCORE_BOUNDARY;
            }
            if (found >= 2 && hay.data[found - 2] == ':' && hay.data[found - 1] == ' ') {
                score += PAL_SCORE_LABEL_BEG;
            }
        }

        if (prev_hi >= 0) {
            if (found == prev_hi + 1) {
                run++;
                score += PAL_SCORE_CONTIG + run * PAL_SCORE_RUN_STEP;
            } else {
                run = 0;
                i32 gap = (i32)isize_min(found - prev_hi - 1, (isize)PAL_SCORE_GAP_CAP);
                score -= gap;
            }
        }
        prev_hi = found;
        hi = found + 1;
    }

    score -= (i32)(hay.len / PAL_SCORE_CHAR);
    return i32_max(0, score);
}

static i32 note_palette_fuzzy_score(Str query, Str hay) {
    Str q = str_trim(query);
    if (q.len <= 0) return 0;
    if (hay.len <= 0) return PAL_SCORE_NO_MATCH;

    isize first_q = 0;
    while (first_q < q.len && (q.data[first_q] == ' ' || q.data[first_q] == '\t')) first_q++;
    if (first_q >= q.len) return 0;

    u8 first_l = ascii_lower(q.data[first_q]);
    i32 best = PAL_SCORE_NO_MATCH;
    for (isize s = 0; s < hay.len; ++s) {
        if (ascii_lower(hay.data[s]) != first_l) continue;
        i32 sc = note_palette_score_from(q, hay, first_q, s);
        if (sc > best) best = sc;
    }
    return best;
}

#include "app/note_quick_open.h"

static i32 note_palette_collect(NoteApp *app, Arena *a, Str q, NotePaletteMatch **out_matches) {
    static struct {
        u64              q_hash;
        isize            q_len;
        b32              has_tab;
        i32              kb_cnt, lang_idx, count;
        NotePaletteMatch items[CMD_COUNT];
    } s_pal;
    isize cmd_count = 0;
    const NoteCmdDef *table = note_commands_table(&cmd_count);
    b32 has_tab = (note_app_active_tab(app) != 0);
    u64 qh = (q.len > 0) ? hash64_str(q) : 0u;
    if (s_pal.count > 0 && s_pal.q_hash == qh && s_pal.q_len == q.len &&
        s_pal.has_tab == has_tab && s_pal.kb_cnt == app->keybind_count &&
        s_pal.lang_idx == app->ui_lang_idx) {
        if (out_matches) *out_matches = s_pal.items;
        return s_pal.count;
    }

    i32 count = 0;
    for (isize i = 0; i < cmd_count && count < (i32)CMD_COUNT; ++i) {
        const NoteCmdDef *cmd = &table[i];
        if ((cmd->flags & CMD_F_PALETTE) == 0) continue;
        if ((cmd->flags & CMD_F_NEEDS_TAB) != 0 && !has_tab) continue;

        i32 sc = 0;
        if (q.len > 0) {
            char kb_buf[NOTE_TITLE_CAP];
            Str sc_s = note_cmd_shortcut_label(app, cmd->id, kb_buf, (isize)sizeof(kb_buf));
            Str hay_en = str_fmt(a, "%s: %s %.*s", cmd->category, cmd->label, (i32)sc_s.len, sc_s.cdata);
            sc = note_palette_fuzzy_score(q, hay_en);
            if (app->ui_lang_idx > 0) {
                Str tc = note_tr_cat(app, str_from_cstr(cmd->category));
                Str tl = note_tr_cstr(app, cmd->label);
                Str hay_tr = str_fmt(a, "%.*s: %.*s %.*s", (i32)tc.len, tc.cdata, (i32)tl.len, tl.cdata,
                                     (i32)sc_s.len, sc_s.cdata);
                i32 sc_tr = note_palette_fuzzy_score(q, hay_tr);
                if (sc_tr > sc) sc = sc_tr;
            }
            if (sc < 0) continue;
        }
        s_pal.items[count].cmd_idx = (i32)i;
        s_pal.items[count].score = sc;
        count++;
    }

    if (q.len > 0) {
        for (i32 i = 1; i < count; ++i) {
            NotePaletteMatch cur = s_pal.items[i];
            i32 j = i - 1;
            while (j >= 0 && s_pal.items[j].score < cur.score) {
                s_pal.items[j + 1] = s_pal.items[j];
                j--;
            }
            s_pal.items[j + 1] = cur;
        }
    }

    s_pal.q_hash = qh;
    s_pal.q_len = q.len;
    s_pal.has_tab = has_tab;
    s_pal.kb_cnt = app->keybind_count;
    s_pal.lang_idx = app->ui_lang_idx;
    s_pal.count = count;
    if (out_matches) *out_matches = s_pal.items;
    return count;
}

static i32 note_palette_match_count(const NoteApp *app) {
    if (!app) return PAL_MAX_VIS_ROWS;
    ArenaTemp sc = scratch_begin(0, 0);
    Str q = STR_EMPTY;
    NotePalMode mode = qo_detect_mode(app, &q);
    NoteApp *mapp = (NoteApp *)app;
    i32 count = 0;
    if (mode == PAL_MODE_COMMANDS) count = note_palette_collect(mapp, sc.arena, q, 0);
    else if (mode == PAL_MODE_SYMBOLS) count = qo_collect_symbols(mapp, q, 0, 0);
    else if (mode == PAL_MODE_FILES) count = qo_collect_files(mapp, q, 0);
    else {
        QoLineRow line_rows[QO_LINE_ROW_MAX];
        count = qo_collect_line_rows(mapp, q, line_rows);
    }
    scratch_end(sc);
    return count;
}

static void note_palette_layout(f32 z, i32 win_h, i32 match_count,
                                i32 *out_top_y, i32 *out_ph, i32 *out_view_h) {
    i32 pad = ui_sc(z, PAL_PAD_DP, PAL_PAD_MIN);
    i32 sh = ui_sc(z, PAL_SEARCH_DP, PAL_SEARCH_MIN_H);
    i32 hh = ui_sc(z, PAL_HINT_DP, PAL_HINT_MIN_H);
    i32 gap = ui_sc(z, PAL_GAP_DP, PAL_GAP_MIN);
    i32 rh = ui_sc(z, PAL_ROW_H_DP, PAL_ROW_MIN_H);
    i32 top_y = ui_sc(z, PAL_TOP_DP, PAL_TOP_MIN);
    i32 max_h = note_pop_fit_dim(z, PAL_MAX_H_DP, PAL_MIN_H, win_h - top_y - POP_EDGE_PAD);
    i32 chrome_h = pad * 2 + sh + hh + gap * 2 + 1;
    i32 vis_rows = i32_clamp(PAL_MIN_VIS_ROWS, match_count, PAL_MAX_VIS_ROWS);
    i32 want_h = chrome_h + vis_rows * rh;
    i32 ph = i32_min(want_h, max_h);
    if (out_top_y) *out_top_y = top_y;
    if (out_ph) *out_ph = ph;
    if (out_view_h) *out_view_h = i32_max(rh, ph - chrome_h);
}

static Rect note_palette_calc_rect(const NoteApp *app, const ChromeAnchors *ca,
                                   i32 win_w, i32 win_h, f32 z) {
    (void)ca;
    i32 top_y = 0;
    i32 ph = 0;
    i32 match_count = note_palette_match_count(app);
    note_palette_layout(z, win_h, match_count, &top_y, &ph, 0);
    i32 pw = note_pop_fit_dim(z, PAL_W_DP, PAL_MIN_W, win_w - POP_EDGE_PAD);
    return rect_clamp_in(rect_make((win_w - pw) / 2, top_y, pw, ph),
                         rect_make(0, 0, win_w, win_h), POP_CLAMP_MARGIN);
}

static void note_palette_handle_text_input(NoteApp *app, const OS_Input *inp,
                                           b32 *out_needs_redraw) {
    if (!app || !inp) return;
    b32 changed = textbox_handle_input(&app->palette_box, inp, &app->frame, 0);
    if (changed) {
        app->pop_kbd_idx = 0;
        mem_zero(&app->palette_scroll, sizeof(app->palette_scroll));
    }
    if ((changed || inp->key_count > 0 || inp->text_len > 0) && out_needs_redraw) {
        *out_needs_redraw = 1;
    }
}

static b32 note_palette_handle_keys(NoteApp *app, const OS_Input *inp, f64 now_sec,
                                    b32 *out_redraw) {
    if (!app || !inp || app->popover != POP_PALETTE || inp->key_count <= 0) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    Str q = STR_EMPTY;
    NotePalMode mode = qo_detect_mode(app, &q);

    NotePaletteMatch *cmd_matches = 0;
    QoSymMatch *sym_matches = 0;
    const QoSymCache *sym_cache = 0;
    QoFileMatch *file_matches = 0;
    QoLineRow line_rows[QO_LINE_ROW_MAX];
    i32 count = 0;

    if (mode == PAL_MODE_COMMANDS) {
        count = note_palette_collect(app, scratch.arena, q, &cmd_matches);
    } else if (mode == PAL_MODE_SYMBOLS) {
        count = qo_collect_symbols(app, q, &sym_matches, &sym_cache);
    } else if (mode == PAL_MODE_FILES) {
        count = qo_collect_files(app, q, &file_matches);
    } else {
        count = qo_collect_line_rows(app, q, line_rows);
    }

    isize cmd_count = 0;
    const NoteCmdDef *table = note_commands_table(&cmd_count);
    (void)cmd_count;

    f32 z = note_app_effective_scale(app);
    i32 win_h = (inp->win_h > 0) ? inp->win_h : app->tw.default_win_h;
    i32 row_h = ui_sc(z, PAL_ROW_H_DP, PAL_ROW_MIN_H);
    i32 view_h = 0;
    note_palette_layout(z, win_h, count, 0, 0, &view_h);

    b32 consumed = 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        i32 nav = note_pop_list_nav_key(app, inp->keys[i].key, count, &app->palette_scroll,
                                        row_h, view_h, 1, out_redraw);
        if (nav == POP_NAV_MOVED) {
            consumed = 1;
        } else if (nav == POP_NAV_COMMIT) {
            if (count > 0) {
                i32 pick = (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < count) ? app->pop_kbd_idx : 0;
                if (mode == PAL_MODE_COMMANDS && cmd_matches) {
                    NoteCmdId cid = table[cmd_matches[pick].cmd_idx].id;
                    qo_reset_file_mode();
                    note_app_close_popover(app, 0);
                    (void)note_cmd_exec(app, cid, now_sec);
                } else if (mode == PAL_MODE_SYMBOLS && sym_matches && sym_cache) {
                    i64 target_ln = sym_cache->items[sym_matches[pick].sym_idx].line + 1;
                    qo_reset_file_mode();
                    note_app_close_popover(app, 0);
                    (void)qo_jump_line_col(app, target_ln, 1);
                } else if (mode == PAL_MODE_FILES && file_matches) {
                    qo_commit_file(app, &file_matches[pick], now_sec);
                } else if (mode == PAL_MODE_LINE && line_rows[pick].can_jump) {
                    i64 tln = line_rows[pick].line;
                    i64 tcol = line_rows[pick].col;
                    qo_reset_file_mode();
                    note_app_close_popover(app, 0);
                    (void)qo_jump_line_col(app, tln, tcol);
                }
                if (out_redraw) *out_redraw = 1;
            }
            consumed = 1;
            break;
        } else if (nav == POP_NAV_ESCAPE) {
            qo_reset_file_mode();
            note_app_close_popover(app, 1);
            consumed = 1;
            break;
        }
    }

    scratch_end(scratch);
    return consumed;
}

static Str note_palette_mode_badge(NotePalMode mode) {
    if (mode == PAL_MODE_FILES) return STR("Files");
    if (mode == PAL_MODE_SYMBOLS) return STR("Symbols");
    if (mode == PAL_MODE_LINE) return STR("Go to Line");
    return STR("Commands");
}

static Str note_palette_empty_msg(NoteApp *app, NotePalMode mode) {
    if (mode == PAL_MODE_FILES) return note_tr(app, STR("No matching files"));
    if (mode == PAL_MODE_SYMBOLS) return note_tr(app, STR("No matching symbols"));
    if (mode == PAL_MODE_LINE) return note_tr(app, STR("No active text document"));
    return note_tr(app, STR("No matching commands"));
}

Str note_palette_hint_str(void);
Str note_palette_hint_str(void) {
    return STR("> Commands \xC2\xB7 @ Symbols \xC2\xB7 : Line \xC2\xB7 ? Files");
}

Str note_palette_placeholder_str(void);
Str note_palette_placeholder_str(void) {
    return STR("Type to search commands, files, symbols, or :line...");
}

static void note_draw_palette_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect, b32 pop_allow_click) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 pad = ui_sc(z, PAL_PAD_DP, PAL_PAD_MIN);
    i32 search_h = ui_sc(z, PAL_SEARCH_DP, PAL_SEARCH_MIN_H);
    i32 hint_h = ui_sc(z, PAL_HINT_DP, PAL_HINT_MIN_H);
    i32 gap = ui_sc(z, PAL_GAP_DP, PAL_GAP_MIN);
    i32 row_h = ui_sc(z, PAL_ROW_H_DP, PAL_ROW_MIN_H);
    i32 sb_w = ui_sc(z, POP_SB_W_DP, POP_SB_MIN_W);
    i32 text_pad = ui_sc(z, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);

    Str q = STR_EMPTY;
    NotePalMode mode = qo_detect_mode(app, &q);

    Rect inner = rect_pad(pop_rect, pad);
    Rect search_r = rect_cut_top(&inner, search_h);
    Str ph_s = note_palette_placeholder_str();
    Str hint_s = note_palette_hint_str();
    NotePopSearchRes sr = note_pop_draw_search_box(ui, puf, 0, search_r, &app->palette_box,
                                                   ph_s, FOCUS_PALETTE,
                                                   app->focus == FOCUS_PALETTE, 0, 1,
                                                   &app->palette_scroll);
    if (sr.cleared) app->pop_kbd_idx = 0;

    Rect hint_r = rect_cut_top(&inner, hint_h);
    Str mbadge = note_palette_mode_badge(mode);
    i32 mbw = os_text_width(OS_FONT_BOLD, f11, mbadge);
    i32 hy = hint_r.y + i32_max(0, (hint_r.h - fm11.line_height) / 2);
    canvas_push_clip(c, hint_r);
    if (hint_r.w > mbw + text_pad * 2) {
        Str fit_hint = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f11, hint_s,
                                          hint_r.w - mbw - text_pad * 2);
        draw_text(c, OS_FONT_REGULAR, f11, hint_r.x + 2, hy, fit_hint, th->muted_text);
        draw_text(c, OS_FONT_BOLD, f11, hint_r.x + hint_r.w - mbw - 2, hy, mbadge, th->accent_bg);
    }
    canvas_pop_clip(c);

    (void)rect_cut_top(&inner, gap);
    draw_rect_fill(c, rect_cut_top(&inner, 1), th->bar_border);
    (void)rect_cut_top(&inner, gap);

    NotePaletteMatch *cmd_matches = 0;
    QoSymMatch *sym_matches = 0;
    const QoSymCache *sym_cache = 0;
    QoFileMatch *file_matches = 0;
    QoLineRow line_rows[QO_LINE_ROW_MAX];
    i32 count = 0;

    if (mode == PAL_MODE_COMMANDS) {
        count = note_palette_collect(app, &app->frame, q, &cmd_matches);
    } else if (mode == PAL_MODE_SYMBOLS) {
        count = qo_collect_symbols(app, q, &sym_matches, &sym_cache);
    } else if (mode == PAL_MODE_FILES) {
        count = qo_collect_files(app, q, &file_matches);
    } else {
        count = qo_collect_line_rows(app, q, line_rows);
    }

    isize cmd_count = 0;
    const NoteCmdDef *table = note_commands_table(&cmd_count);
    (void)cmd_count;

    if (count <= 0) {
        draw_text(c, OS_FONT_REGULAR, f12, inner.x + text_pad,
                  inner.y + (row_h - fm12.line_height) / 2,
                  note_palette_empty_msg(app, mode), th->muted_text);
        return;
    }

    if (app->pop_kbd_idx < 0 || app->pop_kbd_idx >= count) {
        app->pop_kbd_idx = 0;
    }

    f32 tot_h = (f32)(count * row_h);
    Rect list_sb = {0};
    b32 need_sb = 0;
    UiFrame list_f = {0};
    if (!note_pop_begin_scroll_list(ui, puf, &inner, tot_h, sb_w, pop_allow_click,
                                    &app->palette_scroll, &list_sb, &need_sb, &list_f)) {
        return;
    }
    Rect list_r = inner;
    i32 clicked_idx = IDX_NONE;
    NoteCmdId rclick_cmd = CMD_NONE;

    canvas_push_clip(c, list_r);
    Rect row_rem = rect_make(list_r.x, list_r.y - (i32)app->palette_scroll.cur_y,
                             list_r.w, (i32)tot_h);
    for (i32 i = 0; i < count; ++i) {
        Rect rr = rect_cut_top(&row_rem, row_h);
        if (rr.y + rr.h < list_r.y || rr.y > list_r.y + list_r.h) continue;

        Str raw_lbl = STR_EMPTY;
        Str right_s = STR_EMPTY;
        char kb_buf[NOTE_TITLE_CAP];
        NoteCmdId row_cid = CMD_NONE;

        if (mode == PAL_MODE_COMMANDS && cmd_matches) {
            const NoteCmdDef *cmd = &table[cmd_matches[i].cmd_idx];
            row_cid = cmd->id;
            Str badge = note_cmd_badge(app, cmd->id);
            Str sc_s = note_cmd_shortcut_label(app, cmd->id, kb_buf, (isize)sizeof(kb_buf));
            if (badge.len > 0 && sc_s.len > 0) {
                right_s = str_fmt(&app->frame, "[%.*s]  %.*s",
                                  (i32)badge.len, badge.cdata, (i32)sc_s.len, sc_s.cdata);
            } else if (badge.len > 0) {
                right_s = str_fmt(&app->frame, "[%.*s]", (i32)badge.len, badge.cdata);
            } else {
                right_s = sc_s;
            }
            Str tcat = note_tr_cat(app, str_from_cstr(cmd->category));
            Str tlbl = note_tr_cstr(app, cmd->label);
            raw_lbl = str_fmt(&app->frame, "[%.*s] %.*s",
                              (i32)tcat.len, tcat.cdata, (i32)tlbl.len, tlbl.cdata);
        } else if (mode == PAL_MODE_SYMBOLS && sym_matches && sym_cache) {
            const QoSymItem *it = &sym_cache->items[sym_matches[i].sym_idx];
            raw_lbl = str_fmt(&app->frame, "[%s] %s", it->kind, it->label);
            right_s = str_fmt(&app->frame, "Line %lld", (i64)(it->line + 1));
        } else if (mode == PAL_MODE_FILES && file_matches) {
            const QoFileMatch *fm = &file_matches[i];
            raw_lbl = str_from_cstr(fm->display);
            right_s = fm->badge[0] ? str_from_cstr(fm->badge) : STR_EMPTY;
        } else {
            raw_lbl = str_from_cstr(line_rows[i].left);
            right_s = str_from_cstr(line_rows[i].right);
        }

        i32 rw = (right_s.len > 0) ? os_text_width(OS_FONT_REGULAR, f12, right_s) : 0;
        i32 lbl_max_w = i32_max(POP_ROW_MIN_SZ, list_r.w - rw - text_pad * POP_ROW_TEXT_GAP_MUL);
        Str fit_lbl = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f12, raw_lbl, lbl_max_w);
        b32 is_kbd = (i == app->pop_kbd_idx);
        UiBtnResult rres = ui_list_row(&list_f, rr, fit_lbl, right_s, f12, is_kbd, pop_allow_click);
        if (rres.clicked) clicked_idx = i;
        else if (row_cid != CMD_NONE && rres.hovered && list_f.allow_input &&
                 ui->f.inp->btn_pressed[OS_MBTN_RIGHT]) {
            rclick_cmd = row_cid;
        }
    }
    canvas_pop_clip(c);
    if (need_sb) ui_scrollbar(puf, list_sb, tot_h, (f32)list_r.h, &app->palette_scroll);

    if (rclick_cmd != CMD_NONE) {
        note_kbd_assign_open(app, rclick_cmd, ui->f.inp->mouse_x, ui->f.inp->mouse_y);
        *ui->f.needs_redraw = 1;
    } else if (clicked_idx >= 0 && clicked_idx < count) {
        if (mode == PAL_MODE_COMMANDS && cmd_matches) {
            NoteCmdId cid = table[cmd_matches[clicked_idx].cmd_idx].id;
            qo_reset_file_mode();
            note_app_close_popover(app, 0);
            (void)note_cmd_exec(app, cid, ui->now_sec);
        } else if (mode == PAL_MODE_SYMBOLS && sym_matches && sym_cache) {
            i64 tln = sym_cache->items[sym_matches[clicked_idx].sym_idx].line + 1;
            qo_reset_file_mode();
            note_app_close_popover(app, 0);
            (void)qo_jump_line_col(app, tln, 1);
        } else if (mode == PAL_MODE_FILES && file_matches) {
            qo_commit_file(app, &file_matches[clicked_idx], ui->now_sec);
        } else if (mode == PAL_MODE_LINE && line_rows[clicked_idx].can_jump) {
            i64 tln = line_rows[clicked_idx].line;
            i64 tcol = line_rows[clicked_idx].col;
            qo_reset_file_mode();
            note_app_close_popover(app, 0);
            (void)qo_jump_line_col(app, tln, tcol);
        }
        *ui->f.needs_redraw = 1;
    }
}
