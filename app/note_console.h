#pragma once

/*
 * app/note_console.h — Bottom Dock Output Console Full Editable Text Box,
 * Channel Switcher Dropdown, Pinning, Header Toolbar & Clickable Links (Pure C11).
 *
 * Included by app/note_views_dock.h right after app/note_tasks.h.
 */

#include "app/note_console_ansi.h"

/* ---- Keyboard Editing & Focus Input ---- */

b32 note_console_handle_input(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw) {
    NoteConsoleMgr *mgr = ncon_mgr_get(app);
    if (!mgr || !mgr->open || app->focus != FOCUS_CONSOLE || !inp) return 0;
    NoteConsoleChan *ch = ncon_chan_at(mgr, mgr->active_chan);

    for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 ctrl = (m & OS_MOD_CTRL) != 0u;
        b32 shift = (m & OS_MOD_SHIFT) != 0u;
        b32 alt = (m & OS_MOD_ALT) != 0u;
        if (ctrl && !shift && !alt && k == OS_KEY_F) {
            if (!mgr->find_open) {
                mgr->find_open = 1;
                mgr->find_focused = 1;
                textbox_select_all(&mgr->find_box);
                (void)ncon_find_step(mgr, ch, 0);
            } else if (!mgr->find_focused) {
                mgr->find_focused = 1;
                textbox_select_all(&mgr->find_box);
            } else {
                mgr->find_open = 0;
                mgr->find_focused = 0;
            }
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        if (k == OS_KEY_ESCAPE && !ctrl && !alt) {
            if (mgr->chan_menu_open) {
                mgr->chan_menu_open = 0;
            } else if (mgr->find_open) {
                mgr->find_open = 0;
                mgr->find_focused = 0;
            } else {
                if (ch) doc_clear_sel(&ch->doc);
                app->focus = FOCUS_EDITOR;
                app->fast_paint.valid = 0;
            }
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        if (k == OS_KEY_F3 && !ctrl && !alt && mgr->find_open) {
            (void)ncon_find_step(mgr, ch, shift ? -1 : 1);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
    }

    if (mgr->find_open && mgr->find_focused) {
        b32 submit = 0;
        b32 changed = textbox_handle_input(&mgr->find_box, inp, &app->frame, &submit);
        if (changed) (void)ncon_find_step(mgr, ch, 0);
        if (submit) {
            b32 back = 0;
            for (isize i = 0; i < inp->key_count; ++i) {
                if (inp->keys[i].key == OS_KEY_RETURN && (inp->keys[i].mods & OS_MOD_SHIFT) != 0u) back = 1;
            }
            (void)ncon_find_step(mgr, ch, back ? -1 : 1);
        }
        if ((changed || submit) && out_redraw) *out_redraw = 1;
        return 1;
    }

    if (!ch && inp->text_len > 0) ch = ncon_ensure_active_chan(app);
    if (!ch) {
        for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
            if ((inp->keys[i].mods & OS_MOD_CTRL) != 0u && inp->keys[i].key == OS_KEY_V) {
                ch = ncon_ensure_active_chan(app);
                break;
            }
        }
    }
    if (!ch) return 1;

    b32 edited = 0;
    b32 moved = 0;
    i64 pre_bytes = ch->doc.total_bytes;
    i64 pre_edit_lo = ch->doc.cursor;
    i64 slo = 0;
    i64 shi = 0;
    if (doc_sel_range(&ch->doc, &slo, &shi)) pre_edit_lo = slo;

    if (inp->text_len > 0) {
        Str typed = str_make(inp->text_utf8, inp->text_len);
        if (doc_insert_text(&ch->doc, typed, now_sec, 1)) {
            ncon_adjust_spans(ch, pre_edit_lo, ch->doc.total_bytes - pre_bytes);
            edited = 1;
        }
    }

    i32 lh = editor_line_height(app);
    i32 page_rows = i32_max(NCON_PAGE_MIN_ROWS, (ch->last_view_h > 0 ? ch->last_view_h : lh * NCON_PAGE_MIN_ROWS) / lh - 1);

    for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 ctrl = (m & OS_MOD_CTRL) != 0u;
        b32 shift = (m & OS_MOD_SHIFT) != 0u;
        b32 alt = (m & OS_MOD_ALT) != 0u;
        i64 b0 = ch->doc.total_bytes;
        i64 p0 = doc_sel_range(&ch->doc, &slo, &shi) ? slo : ch->doc.cursor;
        if (ctrl && k == OS_KEY_A) {
            doc_select_all(&ch->doc);
            moved = 1;
        } else if (ctrl && k == OS_KEY_C) {
            ncon_copy_to_clipboard(ch, 0);
        } else if (ctrl && k == OS_KEY_X) {
            ncon_copy_to_clipboard(ch, 0);
            b32 has_sel = doc_sel_range(&ch->doc, &slo, &shi);
            i64 adj_pos = p0;
            if (!has_sel) doc_line_bounds(&ch->doc, doc_line_from_offset(&ch->doc, ch->doc.cursor), &adj_pos, 0, 0);
            if (has_sel ? doc_backspace(&ch->doc, 0, 0, now_sec) : doc_delete_line(&ch->doc, now_sec)) {
                ncon_adjust_spans(ch, adj_pos, ch->doc.total_bytes - b0);
                edited = 1;
            }
        } else if (ctrl && k == OS_KEY_V) {
            Str clip = os_clipboard_get(&app->frame);
            if (clip.len > 0 && doc_paste_text(&ch->doc, clip, now_sec)) {
                ncon_adjust_spans(ch, p0, ch->doc.total_bytes - b0);
                edited = 1;
            }
        } else if (ctrl && !shift && k == OS_KEY_Z && note_doc_undo(&ch->doc)) {
            (void)ncon_restore_snap(ch);
            edited = 1;
        } else if (((ctrl && k == OS_KEY_Y) || (ctrl && shift && k == OS_KEY_Z)) && note_doc_redo(&ch->doc)) {
            (void)ncon_restore_snap(ch);
            edited = 1;
        } else if (ctrl && shift && k == OS_KEY_K) {
            i64 ls = 0;
            doc_line_bounds(&ch->doc, doc_line_from_offset(&ch->doc, ch->doc.cursor), &ls, 0, 0);
            if (doc_delete_line(&ch->doc, now_sec)) {
                ncon_adjust_spans(ch, ls, ch->doc.total_bytes - b0);
                edited = 1;
            }
        } else if (k == OS_KEY_RETURN && !alt && doc_insert_newline(&ch->doc, 0, now_sec)) {
            ncon_adjust_spans(ch, p0, ch->doc.total_bytes - b0);
            edited = 1;
        } else if (k == OS_KEY_TAB && !ctrl && !alt && doc_insert_text(&ch->doc, STR("    "), now_sec, 0)) {
            ncon_adjust_spans(ch, p0, ch->doc.total_bytes - b0);
            edited = 1;
        } else if (k == OS_KEY_BACKSPACE && doc_backspace_smart(&ch->doc, ctrl && !shift, ctrl && shift, 0, NCON_TAB_W, now_sec)) {
            ncon_adjust_spans(ch, ch->doc.cursor, ch->doc.total_bytes - b0);
            edited = 1;
        } else if (k == OS_KEY_DELETE && doc_delete(&ch->doc, ctrl, now_sec)) {
            ncon_adjust_spans(ch, p0, ch->doc.total_bytes - b0);
            edited = 1;
        } else if (k == OS_KEY_LEFT || k == OS_KEY_RIGHT) {
            b32 rt = (k == OS_KEY_RIGHT) ? 1 : 0;
            i64 dst = (!shift && !ctrl && doc_sel_range(&ch->doc, &slo, &shi)) ? (rt ? shi : slo)
                    : (ctrl ? (rt ? doc_word_right(&ch->doc, ch->doc.cursor) : doc_word_left(&ch->doc, ch->doc.cursor))
                            : (rt ? doc_step_right(&ch->doc, ch->doc.cursor) : doc_step_left(&ch->doc, ch->doc.cursor)));
            doc_move_cursor(&ch->doc, dst, shift);
            moved = 1;
        } else if ((k == OS_KEY_UP || k == OS_KEY_DOWN) && !alt) {
            doc_move_vertical_logical(&ch->doc, (k == OS_KEY_DOWN) ? 1 : -1, shift);
            moved = 1;
        } else if (k == OS_KEY_HOME || k == OS_KEY_END) {
            if (ctrl) doc_move_cursor(&ch->doc, (k == OS_KEY_END) ? ch->doc.total_bytes : 0, shift);
            else if (k == OS_KEY_END) doc_move_end(&ch->doc, shift);
            else doc_move_home(&ch->doc, shift);
            moved = 1;
        } else if (k == OS_KEY_PAGE_UP || k == OS_KEY_PAGE_DOWN) {
            doc_move_vertical_logical(&ch->doc, (k == OS_KEY_PAGE_DOWN) ? (i64)page_rows : -(i64)page_rows, shift);
            moved = 1;
        }
    }

    if (edited || moved) {
        if (edited) ncon_save_snap(ch);
        else note_undo_break_coalesce(&ch->doc);
        ch->scroll_to_cursor = 1;
        app->caret_blink_epoch = now_sec;
        app->caret_visible = 1;
        app->fast_paint.valid = 0;
        if (out_redraw) *out_redraw = 1;
    }
    return 1;
}

/* ---- ANSI Row Drawing ---- */

static i32 ncon_first_span_ge(const NoteConsoleChan *ch, i64 off) {
    i32 lo = 0;
    i32 hi = ch->span_count;
    while (lo < hi) {
        i32 mid = lo + (hi - lo) / 2;
        if (ch->spans[mid].lo + (i64)ch->spans[mid].len <= off) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

static void ncon_draw_ansi_seg(SwCanvas *c, const ThemePalette *th, const NoteConsoleChan *ch,
                               Str lstr, i64 line_doc_start, i32 seg_s, i32 seg_e,
                               i32 base_x, i32 row_y, i32 text_dy, i32 lh, i32 fpx, i32 ascent) {
    if (seg_e <= seg_s) return;
    i32 pen_x = base_x;
    i32 cur = seg_s;
    i32 sp_i = ncon_first_span_ge(ch, line_doc_start + (i64)seg_s);
    while (cur < seg_e) {
        i64 cur_off = line_doc_start + (i64)cur;
        while (sp_i < ch->span_count && ch->spans[sp_i].lo + (i64)ch->spans[sp_i].len <= cur_off) sp_i++;
        i32 next_b = seg_e;
        const NoteAnsiSpan *act = 0;
        if (sp_i < ch->span_count) {
            const NoteAnsiSpan *sp = &ch->spans[sp_i];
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
        Color fg = th->text;
        Color bg_c = th->bg;
        b32 has_bg = 0;
        b32 has_ul = 0;
        if (act) {
            const NoteAnsiStyle *st = ncon_ansi_style_get(ch, act->style_h);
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
        i32 run_w = (has_bg || has_ul) ? note_measure_span_px(lstr, cur, next_b, pen_x - base_x, OS_FONT_CODE, fpx, NCON_TAB_W) : 0;
        if (has_bg && run_w > 0) draw_rect_fill(c, rect_make(pen_x, row_y, run_w, lh), bg_c);
        i32 tx = pen_x;
        i32 p = cur;
        while (p < next_b) {
            if (lstr.data[p] == '\t') {
                tx += note_measure_span_px(lstr, p, p + 1, tx - base_x, OS_FONT_CODE, fpx, NCON_TAB_W);
                p++;
                continue;
            }
            i32 ts = p;
            while (p < next_b && lstr.data[p] != '\t') p++;
            i32 pen_26 = tx * (1 << OS_FONT_ADV_SHIFT);
            u32 prev_g = 0u;
            (void)draw_text_pen_26_6(c, OS_FONT_CODE, fpx, &pen_26, &prev_g, row_y + text_dy, str_slice(lstr, ts, p), fg, DECO_NONE, 0, 0u);
            tx = (pen_26 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
        }
        if (has_ul && run_w > 0) draw_rect_fill(c, rect_make(pen_x, row_y + text_dy + ascent + 1, run_w, 1), fg);
        pen_x = (has_bg || has_ul) ? (pen_x + run_w) : tx;
        cur = next_b;
    }
}

/* ---- Channel-Scoped Actions, Header Bar & Channel Switcher Dropdown ---- */

static void ncon_rerun_active_chan(NoteApp *app, const NoteConsoleChan *ch, f64 now_sec) {
    if (!app) return;
    if (ch && ch->tab_uid != 0u) {
        i32 ti = note_app_find_tab_by_uid(app, ch->tab_uid);
        if (ti >= 0 && ti < app->tab_count) {
            (void)ntask_run_for_tab(app, &app->tabs[ti], now_sec);
            return;
        }
    }
    if (ch && ch->last_cmd[0]) {
        (void)ntask_rerun_detached(app, ch, now_sec);
        return;
    }
    (void)note_tasks_run_active(app, now_sec);
}

static NoteTab *ncon_link_ref_tab(NoteApp *app, const NoteConsoleChan *ch) {
    if (!app) return 0;
    NoteTab *own_tab = 0;
    if (ch && ch->tab_uid != 0u) {
        i32 ti = note_app_find_tab_by_uid(app, ch->tab_uid);
        if (ti >= 0 && ti < app->tab_count) own_tab = &app->tabs[ti];
    }
    if (ch && ch->last_cwd[0] && !cstr_eq(ch->last_cwd, ".")) {
        NoteTab *ref = arena_push(&app->frame, NoteTab, 1);
        if (ref) {
            cstr_fmt(ref->path, PATH_CAP, "%s/_", ch->last_cwd);
            if (own_tab) ref->lang = own_tab->lang;
            return ref;
        }
    }
    return own_tab ? own_tab : note_app_active_tab(app);
}

static b32 ncon_hdr_btn(const UiFrame *f, Rect *io_row, Str lbl, i32 fpx,
                        i32 btn_h, i32 bpad, i32 gap, b32 enabled, b32 active, b32 accent) {
    i32 bw = os_text_width(OS_FONT_REGULAR, fpx, lbl) + bpad * 2;
    if (io_row->w < bw + gap) return 0;
    Rect slot = rect_cut_right(io_row, bw);
    (void)rect_cut_right(io_row, gap);
    return ui_button(f, rect_center_y(slot, btn_h), lbl, fpx, enabled, active, accent, 0).clicked;
}

static Rect ncon_draw_header(NoteUi *ui, NoteConsoleMgr *mgr, NoteConsoleChan *ch, Rect hdr_r) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_BOLD, f11);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);
    i32 pad_x = ui_sc(z, NCON_PAD_X_DP, NCON_PAD_X_MIN);
    i32 bpad = ui_sc(z, NCON_BTN_PAD_DP, NCON_BTN_PAD_MIN);
    i32 btn_h = ui_sc(z, NCON_HDR_BTN_H_DP, NCON_HDR_BTN_H_MIN);
    note_surface_begin(c, NOTE_WT_DOCK_PANEL, STR("console_hdr"), hdr_r, UI_WF_NONE);
    draw_rect_fill(c, hdr_r, th->bar_bg);
    draw_rect_fill(c, rect_get_top(hdr_r, app->focus == FOCUS_CONSOLE ? NCON_ACCENT_H : 1),
                   app->focus == FOCUS_CONSOLE ? th->accent_bg : th->bar_border);
    draw_rect_fill(c, rect_get_bottom(hdr_r, 1), th->bar_border);
    Rect row = rect_pad_xy(hdr_r, pad_x, 0);

    if (ncon_hdr_btn(&ui->f, &row, STR("\xC3\x97"), f11, btn_h, bpad, NCON_GAP_S, 1, 0, 0)) {
        note_console_set_open(app, 0, 0);
        NoteAppV3State *v3 = note_app_v3_ensure(app);
        if (v3) v3->console_rect = rect_make(0, 0, 0, 0);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    if (ncon_hdr_btn(&ui->f, &row, STR("Tab"), f11, btn_h, bpad, NCON_GAP_S, 1, 0, 0)) {
        (void)note_tasks_open_output(app);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    b32 has_sel = (ch && doc_sel_range(&ch->doc, 0, 0)) ? 1 : 0;
    Str copy_lbl = has_sel ? STR("Copy") : STR("Copy All");
    i32 copy_bw = os_text_width(OS_FONT_REGULAR, f11, copy_lbl) + bpad * 2;
    if (row.w >= copy_bw + NCON_GAP_S) {
        Rect cslot = rect_center_y(rect_cut_right(&row, copy_bw), btn_h);
        (void)rect_cut_right(&row, NCON_GAP_S);
        b32 can_copy = (ch && ch->doc.total_bytes > 0) ? 1 : 0;
        UiBtnResult cres = ui_button(&ui->f, cslot, copy_lbl, f11, can_copy, 0, 0, 0);
        if (cres.hovered) {
            note_chrome_set_tooltip(ui, &app->anchors, cslot,
                                    has_sel ? STR("Copy selected console output") : STR("Copy all console output"), 1);
        }
        if (cres.clicked && ch) {
            ncon_copy_to_clipboard(ch, !has_sel);
            note_app_set_status(app, has_sel ? "Copied console selection to clipboard" : "Copied console output to clipboard");
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    }
    if (ncon_hdr_btn(&ui->f, &row, STR("Clear"), f11, btn_h, bpad, NCON_GAP_S,
                     (ch && ch->doc.total_bytes > 0) ? 1 : 0, 0, 0)) {
        (void)note_console_clear(app, ui->now_sec);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    if (ncon_hdr_btn(&ui->f, &row, STR("Wrap"), f11, btn_h, bpad, NCON_GAP_S, 1, mgr->word_wrap, 0)) {
        mgr->word_wrap = !mgr->word_wrap;
        if (ch) ch->scroll_x = 0;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    if (ncon_hdr_btn(&ui->f, &row, STR("Append"), f11, btn_h, bpad, NCON_GAP_S, 1, mgr->append_mode, mgr->append_mode)) {
        mgr->append_mode = !mgr->append_mode;
        note_app_set_status(app, mgr->append_mode ? "Console mode: Append on run" : "Console mode: Replace on run (undoable)");
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    {
        Str pin_lbl = STR("Pin");
        i32 pin_bw = os_text_width(OS_FONT_REGULAR, f11, pin_lbl) + bpad * 2;
        if (row.w >= pin_bw + NCON_GAP_S) {
            Rect pslot = rect_center_y(rect_cut_right(&row, pin_bw), btn_h);
            (void)rect_cut_right(&row, NCON_GAP_S);
            UiBtnResult pres = ui_button(&ui->f, pslot, pin_lbl, f11, 1, mgr->pinned, mgr->pinned, 0);
            if (pres.hovered) {
                note_chrome_set_tooltip(ui, &app->anchors, pslot,
                                        mgr->pinned ? STR("Unpin console (auto-follow active tab)")
                                                    : STR("Pin console to current channel"), 1);
            }
            if (pres.clicked) {
                mgr->pinned = !mgr->pinned;
                note_app_set_status(app, mgr->pinned ? "Console pinned to current channel"
                                                     : "Console auto-follow enabled");
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        }
    }
    if (ncon_hdr_btn(&ui->f, &row, STR("Re-run"), f11, btn_h, bpad, NCON_GAP_S, 1, 0, 1)) {
        ncon_rerun_active_chan(app, ch, ui->now_sec);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }

    /* Left channel switcher chip (or plain "Output" when 0 channels exist) */
    Rect chip_r = rect_make(row.x, row.y, 0, row.h);
    i32 nch = note_console_chan_count(app);
    if (ch && nch > 0) {
        Str clbl = ncon_chan_label(app, ch);
        Str full_chip = (nch > 1)
                            ? str_fmt(&app->frame, "Output \xC2\xB7 %.*s (%d) \xE2\x96\xBE", (i32)clbl.len, clbl.cdata, nch)
                            : str_fmt(&app->frame, "Output \xC2\xB7 %.*s \xE2\x96\xBE", (i32)clbl.len, clbl.cdata);
        i32 max_cw = i32_min(ui_sc(z, (f32)NCON_CHIP_MAX_W, NCON_CHIP_MIN_W), row.w);
        i32 want_cw = os_text_width(OS_FONT_REGULAR, f11, full_chip) + bpad * 2;
        i32 cw = i32_min(want_cw, max_cw);
        if (cw >= NCON_CHIP_MIN_W) {
            char *ebuf = arena_push_raw(&app->frame, char, NOTE_TITLE_CAP);
            Str draw_chip = ui_ellipsize_text(full_chip, OS_FONT_REGULAR, f11,
                                              i32_max(1, cw - bpad * 2), ebuf, NOTE_TITLE_CAP);
            chip_r = rect_center_y(rect_cut_left(&row, cw), btn_h);
            if (ui_button(&ui->f, chip_r, draw_chip, f11, 1, mgr->chan_menu_open, 0, 1).clicked) {
                mgr->chan_menu_open = !mgr->chan_menu_open;
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
            (void)rect_cut_left(&row, NCON_GAP_S);
        }
    } else {
        Str title = STR("Output");
        i32 tw = os_text_width(OS_FONT_BOLD, f12, title);
        Rect tslot = rect_cut_left(&row, i32_min(tw + NCON_GAP_S, row.w));
        draw_text(c, OS_FONT_BOLD, f12, tslot.x, tslot.y + (tslot.h - fm12.line_height) / 2, title, th->text);
        (void)rect_cut_left(&row, NCON_GAP_S);
    }

    if (ch && ch->has_run && row.w > NCON_CMD_MIN_W) {
        Str pill_s = STR_EMPTY;
        Color pcol = th->success_fg;
        if (ch->last_timed_out) {
            pill_s = str_fmt(&app->frame, "Timeout \xC2\xB7 %d ms", ch->last_elapsed_ms);
            pcol = th->danger_fg;
        } else if (ch->last_diag_count > 0) {
            pill_s = str_fmt(&app->frame, "Exit %d \xC2\xB7 %d %s",
                             ch->last_exit_code, ch->last_diag_count,
                             ch->last_diag_count == 1 ? "diag" : "diags");
            pcol = th->danger_fg;
        } else if (ch->last_exit_code == 0) {
            pill_s = str_fmt(&app->frame, "Exit 0 \xC2\xB7 %d ms", ch->last_elapsed_ms);
            pcol = th->success_fg;
        } else {
            pill_s = str_fmt(&app->frame, "Exit %d \xC2\xB7 %d ms", ch->last_exit_code, ch->last_elapsed_ms);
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

    if (ch && ch->last_cmd[0] && row.w > NCON_CMD_MIN_W) {
        Str cmd_s = str_fmt(&app->frame, "$ %s", ch->last_cmd);
        isize ecap = NCON_CMD_CAP + NCON_GAP_S;
        char *ebuf = arena_push_raw(&app->frame, char, ecap);
        Str fit_cmd = ui_ellipsize_text(cmd_s, OS_FONT_CODE, f11, i32_max(1, row.w - NCON_GAP_S), ebuf, ecap);
        canvas_push_clip(c, row);
        draw_text(c, OS_FONT_CODE, f11, row.x, row.y + (row.h - fm11.line_height) / 2, fit_cmd, th->muted_text);
        canvas_pop_clip(c);
        if (fit_cmd.len < cmd_s.len && ui->f.allow_input && ui->f.inp &&
            ui_region_contains(row, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) {
            note_chrome_set_tooltip(ui, &app->anchors, row, cmd_s, 1);
        }
    }
    note_surface_end(c);
    return chip_r;
}

static Rect ncon_compute_chan_menu_rect(const NoteApp *app, const NoteConsoleMgr *mgr,
                                        Rect chip_r, Rect body_bounds, f32 z) {
    i32 nch = note_console_chan_count(app);
    if (!mgr || !mgr->chan_menu_open || nch <= 0 || body_bounds.w < NCON_CHIP_MIN_W || body_bounds.h < NCON_MENU_ROW_MIN_H) {
        return rect_make(0, 0, 0, 0);
    }
    i32 row_h = ui_sc(z, NCON_MENU_ROW_H_DP, NCON_MENU_ROW_MIN_H);
    i32 mw = i32_clamp(NCON_MENU_MIN_W, ui_sc(z, (f32)NCON_MENU_MAX_W, NCON_MENU_MIN_W),
                       i32_max(NCON_CHIP_MIN_W, body_bounds.w - NCON_MENU_PAD * 2));
    i32 want_h = nch * row_h + NCON_MENU_PAD * 2;
    i32 mh = i32_min(want_h, i32_max(row_h + NCON_MENU_PAD * 2, body_bounds.h - NCON_MENU_PAD));
    i32 mx = i32_clamp(body_bounds.x + NCON_MENU_PAD, chip_r.x,
                       i32_max(body_bounds.x + NCON_MENU_PAD, body_bounds.x + body_bounds.w - mw - NCON_MENU_PAD));
    i32 my = body_bounds.y + 1;
    return rect_make(mx, my, mw, i32_min(mh, i32_max(1, body_bounds.h - 2)));
}

static void ncon_draw_chan_menu(NoteUi *ui, NoteConsoleMgr *mgr, Rect chip_r, Rect menu_r) {
    if (!mgr || !mgr->chan_menu_open || menu_r.w <= 0 || menu_r.h <= 0) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    const OS_Input *inp = ui->f.inp;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 row_h = ui_sc(z, NCON_MENU_ROW_H_DP, NCON_MENU_ROW_MIN_H);
    i32 close_w = ui_sc(z, NCON_MENU_CLOSE_W_DP, NCON_MENU_CLOSE_MIN_W);

    if (ui->f.allow_input && inp->btn_pressed[OS_MBTN_LEFT] &&
        !ui_region_contains(menu_r, inp->mouse_x, inp->mouse_y) &&
        !ui_region_contains(chip_r, inp->mouse_x, inp->mouse_y)) {
        mgr->chan_menu_open = 0;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        return;
    }

    note_surface_begin(c, NOTE_WT_POPOVER, STR("console_chan_menu"), menu_r, UI_WF_NONE);
    draw_rect_fill(c, menu_r, th->bar_bg);
    draw_rect_outline(c, menu_r, th->bar_border, 1);

    Rect inner = rect_pad_xy(menu_r, NCON_MENU_PAD, NCON_MENU_PAD);
    for (i32 i = 1; i <= NCON_MAX_CHANS && inner.h >= row_h; ++i) {
        NoteConsoleChan *item = mgr->chans[i];
        if (!item) continue;
        ConsoleChanH ih = console_chan_h_make((u8)i);
        b32 is_cur = console_chan_h_eq(mgr->active_chan, ih);
        Rect rrow = rect_cut_top(&inner, row_h);
        Rect xbtn = rect_cut_right(&rrow, close_w);
        (void)rect_cut_right(&rrow, NCON_GAP_XS);

        Str lbl = ncon_chan_label(app, item);
        Str row_txt = lbl;
        if (item->has_run) {
            if (item->last_timed_out) {
                row_txt = str_fmt(&app->frame, "%.*s  \xC2\xB7  Timeout", (i32)lbl.len, lbl.cdata);
            } else {
                row_txt = str_fmt(&app->frame, "%.*s  \xC2\xB7  Exit %d", (i32)lbl.len, lbl.cdata, item->last_exit_code);
            }
        }
        char *ebuf = arena_push_raw(&app->frame, char, NOTE_TITLE_CAP);
        Str ell = ui_ellipsize_text(row_txt, OS_FONT_REGULAR, f11,
                                    i32_max(1, rrow.w - NCON_PAD_X_MIN * 2), ebuf, NOTE_TITLE_CAP);
        if (ui_button(&ui->f, rrow, ell, f11, 1, is_cur, 0, 1).clicked) {
            ncon_select_chan(mgr, ih);
            item->is_open = 1;
            app->fast_paint.valid = 0;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            break;
        }
        if (ui_button(&ui->f, xbtn, STR("\xC3\x97"), f11, 1, 0, 0, 1).clicked) {
            ncon_drop_chan_h(app, mgr, ih, 0u);
            if (note_console_chan_count(app) <= 0) mgr->chan_menu_open = 0;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            break;
        }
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
                                        rel_x, OS_FONT_CODE, fpx, NCON_TAB_W);
    return vr->line_doc_start + (i64)bcol;
}

static void ncon_draw_find_bar(NoteUi *ui, NoteConsoleMgr *mgr, NoteConsoleChan *ch, Rect find_r) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    if (ch) {
        u64 fh = hash64_str(textbox_str(&mgr->find_box)) ^ ch->doc.edit_gen ^ (u64)ch->doc.total_bytes ^ ch->tab_uid;
        if (fh != mgr->find_hash) (void)ncon_find_step(mgr, ch, 0);
    }
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 fpad = ui_sc(z, NCON_PAD_X_DP, NCON_PAD_X_MIN);
    i32 bpad = ui_sc(z, NCON_BTN_PAD_DP, NCON_BTN_PAD_MIN);
    i32 btn_h = ui_sc(z, NCON_HDR_BTN_H_DP, NCON_HDR_BTN_H_MIN);
    note_surface_begin(c, NOTE_WT_DOCK_PANEL, STR("console_find"), find_r, UI_WF_NONE);
    draw_rect_fill(c, find_r, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(find_r, 1), th->bar_border);
    Rect frow = rect_pad_xy(rect_make(find_r.x, find_r.y, find_r.w, i32_max(1, find_r.h - 1)), fpad, 2);
    if (ncon_hdr_btn(&ui->f, &frow, STR("\xC3\x97"), f11, btn_h, bpad, NCON_GAP_S, 1, 0, 0)) {
        mgr->find_open = 0;
        mgr->find_focused = 0;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    i32 tb_w = i32_clamp(NCON_FIND_TB_MIN_W, ui_sc(z, NCON_FIND_TB_W_DP, NCON_FIND_TB_MIN_W),
                         i32_min(NCON_FIND_TB_MAX_W, i32_max(NCON_FIND_TB_MIN_W, frow.w / 2)));
    if (frow.w >= tb_w) {
        if (ui_textbox(&ui->f, rect_cut_left(&frow, tb_w), &mgr->find_box, STR("Find in output\xE2\x80\xA6"),
                       mgr->find_focused && app->focus == FOCUS_CONSOLE)) {
            app->focus = FOCUS_CONSOLE;
            mgr->find_focused = 1;
            app->anchors.textbox_clicked = 1;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
        (void)rect_cut_left(&frow, NCON_GAP_S);
    }
    i32 pw = os_text_width(OS_FONT_REGULAR, f11, STR("Prev")) + bpad * 2;
    if (frow.w >= pw && ui_button(&ui->f, rect_center_y(rect_cut_left(&frow, pw), btn_h),
                                  STR("Prev"), f11, mgr->match_count > 0, 0, 0, 0).clicked) {
        (void)ncon_find_step(mgr, ch, -1);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_left(&frow, NCON_GAP_S);
    i32 nw = os_text_width(OS_FONT_REGULAR, f11, STR("Next")) + bpad * 2;
    if (frow.w >= nw && ui_button(&ui->f, rect_center_y(rect_cut_left(&frow, nw), btn_h),
                                  STR("Next"), f11, mgr->match_count > 0, 0, 0, 0).clicked) {
        (void)ncon_find_step(mgr, ch, 1);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_left(&frow, NCON_GAP_S);
    if (mgr->find_box.len > 0 && frow.w > fpad * 2) {
        char mb[NCON_FIND_BADGE_N];
        cstr_fmt(mb, (isize)sizeof(mb), "%d %s", mgr->match_count, mgr->match_count == 1 ? "match" : "matches");
        OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
        canvas_push_clip(c, frow);
        draw_text(c, OS_FONT_REGULAR, f11, frow.x, frow.y + (frow.h - fm11.line_height) / 2,
                  str_from_cstr(mb), mgr->match_count > 0 ? th->muted_text : th->danger_fg);
        canvas_pop_clip(c);
    }
    note_surface_end(c);
}

f32 note_console_calc_max_scroll(i32 tot_rows, i32 text_h, i32 lh) {
    if (tot_rows <= 0 || lh <= 0) return 0.0f;
    i32 vis_rows = i32_max(1, text_h / lh);
    return (f32)(i32_max(0, tot_rows - vis_rows) * lh);
}

static void note_console_draw(NoteUi *ui, Rect dock_r) {
    if (!ui || !ui->app || !ui->f.c || !ui->f.inp) return;
    NoteApp *app = ui->app;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    NoteConsoleMgr *mgr = ncon_mgr_get(app);
    if (!mgr || !mgr->open) {
        if (v3) v3->console_rect = rect_make(0, 0, 0, 0);
        return;
    }
    PROF_BEGIN("note_console_draw");

    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 hdr_h = ui_sc(z, NCON_HDR_H_DP, NCON_HDR_MIN_H);
    if (dock_r.h <= hdr_h + NCON_PAD_Y_MIN * 2) {
        if (v3) v3->console_rect = rect_make(0, 0, 0, 0);
        PROF_END();
        return;
    }
    if (v3) v3->console_rect = dock_r;

    NoteConsoleChan *ch = ncon_chan_at(mgr, mgr->active_chan);
    Rect hdr_r = rect_cut_top(&dock_r, hdr_h);
    Rect chip_r = ncon_draw_header(ui, mgr, ch, hdr_r);
    ch = ncon_chan_at(mgr, mgr->active_chan);
    Rect menu_r = ncon_compute_chan_menu_rect(app, mgr, chip_r, dock_r, z);
    b32 menu_blocks = (menu_r.w > 0 && menu_r.h > 0 &&
                       ui_region_contains(menu_r, inp->mouse_x, inp->mouse_y)) ? 1 : 0;

    if (mgr->find_open && dock_r.h > hdr_h + NCON_PAD_Y_MIN * 2) {
        Rect find_r = rect_cut_top(&dock_r, hdr_h);
        ncon_draw_find_bar(ui, mgr, ch, find_r);
    }

    i32 sb_w = ui_sc(z, app->tw.sbar_w, NCON_SB_MIN_W);
    Rect body_r = dock_r;
    Rect sb_r = rect_cut_right(&body_r, sb_w);
    b32 show_hbar = (!mgr->word_wrap && ch && body_r.h > sb_w * 2 && (ch->scroll_x > 0 || ch->max_line_px > body_r.w)) ? 1 : 0;
    Rect hbar_r = show_hbar ? rect_cut_bottom(&body_r, sb_w) : rect_make(0, 0, 0, 0);
    if (show_hbar) sb_r.h = i32_max(0, sb_r.h - sb_w);
    f32 dpi = editor_dpi(app);
    i32 fpx = editor_font_px(app);
    i32 lh = editor_line_height(app);
    OS_FontMetrics fm = os_font_metrics(OS_FONT_CODE, fpx);
    i32 pad_x = ui_sc(z, NCON_PAD_X_DP, NCON_PAD_X_MIN);
    i32 pad_y = ui_sc(z, NCON_PAD_Y_DP, NCON_PAD_Y_MIN);
    i32 text_dy = (lh - fm.line_height) / 2;
    Rect text_r = rect_pad_xy(body_r, pad_x, pad_y);
    i32 wrap_w = i32_max(NCON_MIN_WRAP_W, text_r.w);

    if (!ch) {
        b32 hot_empty = note_editor_canvas_begin(c, inp, ui->f.allow_input && !menu_blocks, body_r);
        if (hot_empty && ui->f.cursor) *ui->f.cursor = OS_CURSOR_IBEAM;
        if (hot_empty && inp->btn_pressed[OS_MBTN_LEFT]) {
            note_app_close_popover(app, 1);
            app->focus = FOCUS_CONSOLE;
            mgr->find_focused = 0;
            if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
        draw_rect_fill(c, body_r, th->bg);
        canvas_push_clip(c, text_r);
        draw_text(c, OS_FONT_CODE, fpx, text_r.x, text_r.y + text_dy,
                  STR("No output yet. Press Ctrl+F5 or Shift+F5 to run a file task (or type notes here)."), th->muted_text);
        canvas_pop_clip(c);
        note_editor_canvas_end(c);
        if (sb_r.w > 0) draw_rect_fill(c, sb_r, th->scroll_track);
        ncon_draw_chan_menu(ui, mgr, chip_r, menu_r);
        PROF_END();
        return;
    }

    ch->last_view_h = i32_max(lh, text_r.h);
    ch->last_wrap_w = wrap_w;
    i32 tot_rows = ncon_total_vis_rows(mgr, ch, fpx, wrap_w);
    i32 vis_rows = i32_max(1, text_r.h / i32_max(1, lh));
    f32 content_h = (f32)(tot_rows * lh);
    f32 view_h = (f32)(vis_rows * lh);
    f32 max_scroll = note_console_calc_max_scroll(tot_rows, text_r.h, lh);
    if (ch->scroll_to_end) {
        ch->scroll.target_y = ch->scroll.cur_y = max_scroll;
        ch->scroll_to_end = 0;
        ch->scroll_to_cursor = 0;
    } else if (ch->scroll_to_cursor) {
        i32 crow = ncon_cursor_vis_row(mgr, ch, fpx, wrap_w);
        f32 cy0 = (f32)(crow * lh);
        if (cy0 < ch->scroll.cur_y) ch->scroll.cur_y = cy0;
        else if (cy0 + (f32)lh > ch->scroll.cur_y + view_h) ch->scroll.cur_y = (f32)(i32_max(0, crow - vis_rows + 1) * lh);
        ch->scroll.target_y = ch->scroll.cur_y = f32_clamp(0.0f, ch->scroll.cur_y, max_scroll);
        ch->scroll_to_cursor = 0;
    }
    b32 hot = note_editor_canvas_begin(c, inp, ui->f.allow_input && !menu_blocks && !ch->scroll.dragging_bar && !mgr->dragging_hbar, body_r);
    if (hot && ui->f.cursor) *ui->f.cursor = OS_CURSOR_IBEAM;
    if (hot && (ui_wheel_has_y(inp) || ui_wheel_has_x(inp))) {
        f32 h_axis = ui_wheel_horiz_axis(inp);
        if (!mgr->word_wrap && f32_abs(h_axis) > OS_SCROLL_EPS) {
            i32 max_sx = i32_max(0, ch->max_line_px - body_r.w);
            ch->scroll_x = i32_clamp(0, ch->scroll_x + (i32)(h_axis * (f32)NCON_HSCROLL_STEP), max_sx);
        } else if (ui_wheel_has_y(inp)) {
            f32 step_px = inp->scroll_is_smooth ? (inp->scroll_y * (f32)lh) : (inp->scroll_y * (f32)(lh * NCON_WHEEL_ROWS));
            ch->scroll.target_y = ch->scroll.cur_y = f32_clamp(0.0f, ch->scroll.target_y + step_px, max_scroll);
        }
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    ch->scroll.cur_y = f32_clamp(0.0f, ch->scroll.cur_y, max_scroll);
    ch->scroll.target_y = f32_clamp(0.0f, ch->scroll.target_y, max_scroll);

    NoteConVisRow *rows = arena_push_raw(&app->frame, NoteConVisRow, NCON_MAX_VIS_ROWS);
    Str *row_lines = arena_push_raw(&app->frame, Str, NCON_MAX_VIS_ROWS);
    i32 rcnt = 0;
    i32 first_vrow = i32_max(0, (i32)(ch->scroll.cur_y / (f32)lh));
    i32 cur_vrow = 0;
    i32 y_off = (i32)ch->scroll.cur_y - first_vrow * lh;
    i32 draw_y = text_r.y - y_off;
    i64 tot_lines = doc_total_lines(&ch->doc);
    i64 start_ln = ncon_line_for_vrow(mgr, ch, first_vrow, &cur_vrow);
    NoteWrapSeg *segs = arena_push_raw(&app->frame, NoteWrapSeg, NOTE_WRAP_MAX_SEGS);
    ArenaTemp lsc = scratch_begin(0, 0);
    u8 *tmp_lbuf = arena_push_raw(lsc.arena, u8, NOTE_LINE_READ_CAP);
    for (i64 ln = start_ln; ln < tot_lines && rcnt < NCON_MAX_VIS_ROWS && draw_y < text_r.y + text_r.h; ++ln) {
        i64 lstart = 0;
        i64 got = doc_read_line(&ch->doc, ln, tmp_lbuf, NOTE_LINE_READ_CAP, &lstart, 0);
        Str tmp_str = str_make(tmp_lbuf, (isize)got);
        i32 nseg = mgr->word_wrap ? i32_max(1, note_wrap_line(tmp_str, OS_FONT_CODE, fpx, NCON_TAB_W, wrap_w, segs, NOTE_WRAP_MAX_SEGS)) : 1;
        if (!mgr->word_wrap) segs[0] = (NoteWrapSeg){ 0, (i32)tmp_str.len, 0 };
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

    i32 base_x = text_r.x - (mgr->word_wrap ? 0 : ch->scroll_x);

    /* Channel-scoped Ctrl+Click file:line:col links inside console output */
    b32 link_clicked = 0;
    NoteLinkSpan hl_link = {0};
    i64 hl_link_ln = IDX_NONE;
    if (hot && !ch->selecting && rcnt > 0 && ui_region_contains(text_r, inp->mouse_x, inp->mouse_y)) {
        for (i32 ri = 0; ri < rcnt; ++ri) {
            if (inp->mouse_y < rows[ri].y || inp->mouse_y >= rows[ri].y + lh) continue;
            i32 rel_x = inp->mouse_x - base_x;
            i32 seg_w = note_measure_span_px(row_lines[ri], rows[ri].seg_start, rows[ri].seg_end,
                                             0, OS_FONT_CODE, fpx, NCON_TAB_W);
            if (rel_x >= 0 && rel_x < seg_w) {
                i32 bcol = (i32)note_byte_from_x_px(row_lines[ri], rows[ri].seg_start, rows[ri].seg_end,
                                                    rel_x, OS_FONT_CODE, fpx, NCON_TAB_W);
                NoteLinkSpan sp;
                NoteTab *ref_tab = ncon_link_ref_tab(app, ch);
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
        mgr->find_focused = 0;
        app->caret_blink_epoch = ui->now_sec;
        app->caret_visible = 1;
        note_undo_break_coalesce(&ch->doc);
        i64 hit = ncon_hit_offset(rows, row_lines, rcnt, inp->mouse_x, inp->mouse_y, base_x, lh, fpx);
        b32 near_prev = (i32_abs(inp->mouse_x - ch->last_click_x) <= NCON_DBLCLK_DIST &&
                         i32_abs(inp->mouse_y - ch->last_click_y) <= NCON_DBLCLK_DIST &&
                         (ui->now_sec - ch->last_click_sec) <= NCON_DBLCLK_SEC) ? 1 : 0;
        ch->click_count = near_prev ? ((ch->click_count % NCON_CLICK_LINE) + 1) : 1;
        ch->last_click_sec = ui->now_sec;
        ch->last_click_x = inp->mouse_x;
        ch->last_click_y = inp->mouse_y;

        if ((inp->mods & OS_MOD_SHIFT) != 0u) {
            doc_move_cursor(&ch->doc, hit, 1);
        } else if (ch->click_count == NCON_CLICK_WORD) {
            i64 wlo = 0;
            i64 whi = 0;
            doc_expand_word_at(&ch->doc, hit, &wlo, &whi);
            ch->doc.sel_anchor = wlo;
            ch->doc.cursor = whi;
            ch->doc.has_sel = (whi > wlo) ? 1 : 0;
        } else if (ch->click_count == NCON_CLICK_LINE) {
            doc_move_cursor(&ch->doc, hit, 0);
            doc_select_line(&ch->doc);
        } else {
            doc_move_cursor(&ch->doc, hit, 0);
            ch->selecting = 1;
        }
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    if (ch->selecting) {
        if (inp->btn_down[OS_MBTN_LEFT] && rcnt > 0) {
            i64 drag_off = ncon_hit_offset(rows, row_lines, rcnt, inp->mouse_x, inp->mouse_y, base_x, lh, fpx);
            if (drag_off != ch->doc.cursor) {
                doc_move_cursor(&ch->doc, drag_off, 1);
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        } else {
            ch->selecting = 0;
        }
    }

    /* Paint body background, selection, ANSI text & caret */
    draw_rect_fill(c, body_r, th->bg);
    canvas_push_clip(c, text_r);
    i64 cur_ln = doc_line_from_offset(&ch->doc, ch->doc.cursor);
    i64 sel_lo = 0;
    i64 sel_hi = 0;
    b32 has_sel = doc_sel_range(&ch->doc, &sel_lo, &sel_hi);
    i32 caret_w = ui_sc(dpi, (f32)NE_CARET_W_MIN, NE_CARET_W_MIN);

    if (ch->doc.total_bytes == 0) {
        draw_text(c, OS_FONT_CODE, fpx, text_r.x, text_r.y + text_dy,
                  STR("No output yet. Press Ctrl+F5 or Shift+F5 to run a file task (or type notes here)."), th->muted_text);
    }

    i32 vis_max_px = 0;
    for (i32 ri = 0; ri < rcnt; ++ri) {
        const NoteConVisRow *vr = &rows[ri];
        Str lstr = row_lines[ri];
        if (!mgr->word_wrap) {
            i32 lw = note_measure_span_px(lstr, vr->seg_start, vr->seg_end, 0, OS_FONT_CODE, fpx, NCON_TAB_W) + pad_x * 2;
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
                                                        0, OS_FONT_CODE, fpx, NCON_TAB_W);
                i32 sx1 = base_x + note_measure_span_px(lstr, vr->seg_start, (i32)(i64_max(ov_lo, ov_hi) - vr->line_doc_start),
                                                        0, OS_FONT_CODE, fpx, NCON_TAB_W);
                if (nl_sel) sx1 += NE_SEL_EOL_MIN_W;
                if (sx1 > sx0) draw_rect_fill(c, rect_make(sx0, vr->y, sx1 - sx0, lh), th->sel_bg);
            }
        }
        ncon_draw_ansi_seg(c, th, ch, lstr, vr->line_doc_start, vr->seg_start, vr->seg_end,
                           base_x, vr->y, text_dy, lh, fpx, fm.ascent);
        if (hl_link_ln == vr->line_idx) {
            i32 vs = i32_clamp(vr->seg_start, hl_link.byte_s, vr->seg_end);
            i32 ve = i32_clamp(vs, hl_link.byte_e, vr->seg_end);
            if (ve > vs) {
                i32 lx0 = base_x + note_measure_span_px(lstr, vr->seg_start, vs, 0, OS_FONT_CODE, fpx, NCON_TAB_W);
                i32 lx1 = base_x + note_measure_span_px(lstr, vr->seg_start, ve, 0, OS_FONT_CODE, fpx, NCON_TAB_W);
                draw_rect_fill(c, rect_make(lx0, vr->y + lh - 2, lx1 - lx0, 1), th->accent_bg);
            }
        }
        if (app->focus == FOCUS_CONSOLE && app->caret_visible && vr->line_idx == cur_ln) {
            i32 rel_c = (i32)(ch->doc.cursor - vr->line_doc_start);
            if (rel_c >= vr->seg_start && (rel_c < vr->seg_end || vr->is_last_subrow)) {
                i32 cx = base_x + note_measure_span_px(lstr, vr->seg_start, i32_min(rel_c, vr->seg_end),
                                                       0, OS_FONT_CODE, fpx, NCON_TAB_W);
                draw_rect_fill(c, rect_make(cx, vr->y + 1, caret_w, i32_max(NE_CARET_MIN_H, lh - 2)), th->caret);
            }
        }
    }
    canvas_pop_clip(c);
    note_editor_canvas_end(c);

    if (!mgr->word_wrap) {
        ch->max_line_px = mgr->dragging_hbar ? i32_max(ch->max_line_px, vis_max_px) : vis_max_px;
        if (show_hbar) {
            i32 eff_tot = i32_max(ch->max_line_px, ch->scroll_x + body_r.w);
            i32 max_sx = i32_max(0, eff_tot - body_r.w);
            b32 hdrag = 0;
            f64 hfrac = 0.0;
            note_tbl_draw_sbar(ui, hbar_r, 1, 0, (f64)i32_max(1, body_r.w) / (f64)i32_max(1, eff_tot),
                               max_sx > 0 ? ((f64)ch->scroll_x / (f64)max_sx) : 0.0,
                               max_sx > 0, &mgr->dragging_hbar, &mgr->hbar_grab_x, &hdrag, &hfrac);
            if (hdrag) {
                ch->scroll_x = i32_clamp(0, (i32)(hfrac * (f64)max_sx + NCON_HBAR_HALF), max_sx);
                if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
            }
        } else {
            mgr->dragging_hbar = 0;
            if (ch->max_line_px > body_r.w && ui->f.needs_redraw) *ui->f.needs_redraw = 1;
        }
    } else {
        mgr->dragging_hbar = 0;
        ch->max_line_px = 0;
    }
    if (sb_r.w > 0) {
        draw_rect_fill(c, sb_r, th->scroll_track);
        if (max_scroll > 0.5f) ui_scrollbar(&ui->f, sb_r, content_h, view_h, &ch->scroll);
    }

    ncon_draw_chan_menu(ui, mgr, chip_r, menu_r);
    PROF_END();
}
