#pragma once

/*
 * app/note_word_codes.h — WordPerfect 5.1/6.x Reveal Codes Bottom Split Pane (Pure C11).
 *
 * Included by app/note_views.c (via app/note_views_dock.h).
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, zero verify-ui violations.
 */

#include "app/note_word_fmt.h"

enum {
    WCOD_MAX_TOKS      = 128,
    WCOD_LABEL_CAP     = 24,
    WCOD_HDR_H_MIN     = 20,
    WCOD_CLOSE_W_MIN   = 22,
    WCOD_PAD_X_MIN     = 6,
    WCOD_PILL_PAD_X    = 4,
    WCOD_PILL_GAP_X    = 2,
    WCOD_CARET_W_MIN   = 2,
    WCOD_CTX_LINES     = 3,
    WCOD_ROW_H_MIN     = 18,
    WCOD_TAG_HEADING   = 1,
    WCOD_TAG_INLINE    = 2,
    WCOD_TAG_BLOCK     = 3,
    WCOD_TAG_DIRECTIVE = 4,
    WCOD_TAG_EOL       = 5,
    WCOD_LINK_SCAN_MAX = 256,
    WCOD_U_OPEN_LEN    = 3,
    WCOD_U_CLOSE_LEN   = 4,
    WCOD_BEVEL_HI_A    = 72,
    WCOD_BEVEL_LO_A    = 96,
    WCOD_PILL_TINT_A   = 56,
};

static const f32 WCOD_HDR_H_DP   = 22.0f;
static const f32 WCOD_CLOSE_W_DP = 24.0f;
static const f32 WCOD_PAD_X_DP   = 8.0f;

typedef struct {
    i32  raw_s;
    i32  raw_e;
    b32  is_tag;
    u8   kind;
    char label[WCOD_LABEL_CAP];
} WordCodeTok;

static void word_codes_push(WordCodeTok *toks, i32 *io_n, i32 rs, i32 re,
                            b32 is_tag, u8 kind, Str label) {
    if (*io_n >= WCOD_MAX_TOKS) return;
    WordCodeTok *tk = &toks[(*io_n)++];
    tk->raw_s = rs;
    tk->raw_e = re;
    tk->is_tag = is_tag;
    tk->kind = kind;
    isize n = isize_min(label.len, (isize)WCOD_LABEL_CAP - 1);
    if (n > 0) mem_copy(tk->label, label.data, (usize)n);
    tk->label[n] = 0;
}

static isize word_codes_try_link_close(Str line, isize pos) {
    isize lim = isize_min(line.len, pos + WCOD_LINK_SCAN_MAX);
    isize rb = IDX_NONE;
    for (isize i = pos + 1; i < lim; ++i) {
        if (line.data[i] == ']') {
            rb = i;
            break;
        }
    }
    if (rb == IDX_NONE || rb + 2 >= line.len || line.data[rb + 1] != '(') return IDX_NONE;
    for (isize i = rb + 2; i < lim; ++i) {
        if (line.data[i] == ')') return i;
    }
    return IDX_NONE;
}

static i32 word_codes_tokenize_line(Str line, WordCodeTok *toks) {
    i32 n = 0;
    if (word_fmt_is_pagebreak_line(line)) {
        word_codes_push(toks, &n, 0, (i32)line.len, 1, WCOD_TAG_DIRECTIVE, STR("[PageBreak]"));
        word_codes_push(toks, &n, (i32)line.len, (i32)line.len, 1, WCOD_TAG_EOL, STR("[\xC2\xB6]"));
        return n;
    }
    i32 al = word_fmt_parse_align_line(line);
    if (al != WFMT_ALIGN_NONE) {
        Str al_lbl = STR("[Align:L]");
        if (al == WFMT_ALIGN_CENTER_V) al_lbl = STR("[Align:C]");
        else if (al == WFMT_ALIGN_RIGHT_V) al_lbl = STR("[Align:R]");
        else if (al == WFMT_ALIGN_JUST_V) al_lbl = STR("[Align:J]");
        word_codes_push(toks, &n, 0, (i32)line.len, 1, WCOD_TAG_DIRECTIVE, al_lbl);
        word_codes_push(toks, &n, (i32)line.len, (i32)line.len, 1, WCOD_TAG_EOL, STR("[\xC2\xB6]"));
        return n;
    }

    isize p = 0;
    NoteWordBlockPrefix bp = note_word_parse_block_prefix(line, 1);
    if (bp.kind == WORD_FMT_H1) {
        char hbuf[WCOD_LABEL_CAP];
        cstr_fmt(hbuf, (isize)sizeof(hbuf), "[H%d]", bp.head_lvl);
        word_codes_push(toks, &n, 0, (i32)bp.pfx_end, 1, WCOD_TAG_HEADING, str_from_cstr(hbuf));
        p = bp.pfx_end;
    } else if (bp.kind != 0) {
        Str blbl = STR("[Num]");
        if (bp.kind == WORD_FMT_QUOTE) blbl = STR("[Quote]");
        else if (bp.kind == WORD_FMT_CHECKBOX) blbl = bp.check_done ? STR("[Check:X]") : STR("[Check]");
        else if (bp.kind == WORD_FMT_BULLET) blbl = STR("[Bullet]");
        word_codes_push(toks, &n, (i32)bp.ind_end, (i32)bp.pfx_end, 1, WCOD_TAG_BLOCK, blbl);
        p = bp.pfx_end;
    }

    b32 in_bold = 0;
    b32 in_ital = 0;
    b32 in_strike = 0;
    b32 in_hl = 0;
    b32 in_code = 0;
    isize link_rb = IDX_NONE;
    isize link_rp = IDX_NONE;
    isize text_s = p;

    while (p < line.len && n < WCOD_MAX_TOKS - 2) {
        u8 ch = line.data[p];
        isize tag_len = 0;
        Str tag_lbl = STR_EMPTY;

        if (link_rb != IDX_NONE && p == link_rb) {
            tag_len = link_rp - link_rb + 1;
            tag_lbl = STR("[/Link]");
            link_rb = IDX_NONE;
            link_rp = IDX_NONE;
        } else if (ch == '*' && p + 1 < line.len && line.data[p + 1] == '*') {
            tag_len = 2;
            tag_lbl = in_bold ? STR("[/Bold]") : STR("[Bold]");
            in_bold = !in_bold;
        } else if (ch == '*') {
            tag_len = 1;
            tag_lbl = in_ital ? STR("[/Italic]") : STR("[Italic]");
            in_ital = !in_ital;
        } else if (ch == '<' && p + WCOD_U_OPEN_LEN <= line.len &&
                   str_eq_nocase(str_slice(line, p, p + WCOD_U_OPEN_LEN), STR("<u>"))) {
            tag_len = WCOD_U_OPEN_LEN;
            tag_lbl = STR("[U]");
        } else if (ch == '<' && p + WCOD_U_CLOSE_LEN <= line.len &&
                   str_eq_nocase(str_slice(line, p, p + WCOD_U_CLOSE_LEN), STR("</u>"))) {
            tag_len = WCOD_U_CLOSE_LEN;
            tag_lbl = STR("[/U]");
        } else if (ch == '~' && p + 1 < line.len && line.data[p + 1] == '~') {
            tag_len = 2;
            tag_lbl = in_strike ? STR("[/Strike]") : STR("[Strike]");
            in_strike = !in_strike;
        } else if (ch == '=' && p + 1 < line.len && line.data[p + 1] == '=') {
            tag_len = 2;
            tag_lbl = in_hl ? STR("[/Hl]") : STR("[Hl]");
            in_hl = !in_hl;
        } else if (ch == '`') {
            tag_len = 1;
            tag_lbl = in_code ? STR("[/Code]") : STR("[Code]");
            in_code = !in_code;
        } else if (ch == '[' && link_rb == IDX_NONE) {
            isize rp = word_codes_try_link_close(line, p);
            if (rp != IDX_NONE) {
                isize rb = p + 1;
                while (rb < rp && line.data[rb] != ']') rb++;
                link_rb = rb;
                link_rp = rp;
                tag_len = 1;
                tag_lbl = STR("[Link]");
            }
        }

        if (tag_len > 0) {
            if (p > text_s) {
                word_codes_push(toks, &n, (i32)text_s, (i32)p, 0, 0u, STR_EMPTY);
            }
            word_codes_push(toks, &n, (i32)p, (i32)(p + tag_len), 1, WCOD_TAG_INLINE, tag_lbl);
            p += tag_len;
            text_s = p;
        } else {
            p++;
        }
    }
    if (line.len > text_s && n < WCOD_MAX_TOKS - 1) {
        word_codes_push(toks, &n, (i32)text_s, (i32)line.len, 0, 0u, STR_EMPTY);
    }
    word_codes_push(toks, &n, (i32)line.len, (i32)line.len, 1, WCOD_TAG_EOL, STR("[\xC2\xB6]"));
    return n;
}

static Color word_codes_tag_tint(const ThemePalette *th, u8 kind) {
    Color base = th->accent_bg;
    if (kind == WCOD_TAG_HEADING) base = th->syn[SYN_KEYWORD];
    else if (kind == WCOD_TAG_BLOCK) base = th->syn[SYN_TYPE];
    else if (kind == WCOD_TAG_DIRECTIVE) base = th->syn[SYN_PREPROC];
    else if (kind == WCOD_TAG_EOL) base = th->muted_text;
    return rgba(base.r, base.g, base.b, WCOD_PILL_TINT_A);
}

static void word_codes_draw_bevel_pill(SwCanvas *c, const ThemePalette *th, Rect pr,
                                       Str lbl, i32 fpx, u8 kind, b32 hot, b32 cur_on) {
    draw_rect_fill(c, pr, th->tab_bg);
    draw_rect_fill(c, pr, word_codes_tag_tint(th, kind));
    /* Classic WordPerfect 3D bevel: bright top/left, darker bottom/right */
    Color hi = rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, WCOD_BEVEL_HI_A);
    Color lo = rgba(0, 0, 0, WCOD_BEVEL_LO_A);
    if (hot || cur_on) {
        draw_rect_outline(c, pr, th->accent_bg, 1);
    } else {
        draw_rect_fill(c, rect_get_top(pr, 1), hi);
        draw_rect_fill(c, rect_get_left(pr, 1), hi);
        draw_rect_fill(c, rect_get_bottom(pr, 1), lo);
        draw_rect_fill(c, rect_get_right(pr, 1), lo);
    }
    OS_FontMetrics fm = os_font_metrics(OS_FONT_BOLD, fpx);
    i32 tw = os_text_width(OS_FONT_BOLD, fpx, lbl);
    i32 tx = pr.x + i32_max(1, (pr.w - tw) / 2);
    i32 ty = pr.y + (pr.h - fm.line_height) / 2;
    draw_text(c, OS_FONT_BOLD, fpx, tx, ty, lbl, kind == WCOD_TAG_EOL ? th->muted_text : th->text);
}

static i32 word_codes_measure_caret_x(Str line, const WordCodeTok *toks, i32 ntok,
                                      i32 rel_cur, i32 fpx, i32 pill_pad, i32 pill_gap) {
    i32 x = 0;
    for (i32 i = 0; i < ntok; ++i) {
        const WordCodeTok *tk = &toks[i];
        if (tk->is_tag) {
            if (rel_cur <= tk->raw_s) return x;
            Str lbl = str_from_cstr(tk->label);
            i32 pw = os_text_width(OS_FONT_BOLD, fpx, lbl) + pill_pad * 2;
            x += pw + pill_gap;
            if (rel_cur < tk->raw_e) return x - pill_gap;
        } else {
            if (rel_cur <= tk->raw_s) return x;
            if (rel_cur <= tk->raw_e) {
                return x + os_text_width(OS_FONT_MONO, fpx, str_slice(line, tk->raw_s, rel_cur));
            }
            x += os_text_width(OS_FONT_MONO, fpx, str_slice(line, tk->raw_s, tk->raw_e));
        }
    }
    return x;
}

static i32 word_codes_measure_row_w(Str line, const WordCodeTok *toks, i32 ntok,
                                    i32 fpx, i32 pill_pad, i32 pill_gap) {
    i32 w = 0;
    for (i32 i = 0; i < ntok; ++i) {
        const WordCodeTok *tk = &toks[i];
        if (tk->is_tag) {
            w += os_text_width(OS_FONT_BOLD, fpx, str_from_cstr(tk->label)) + pill_pad * 2 + pill_gap;
        } else {
            w += os_text_width(OS_FONT_MONO, fpx, str_slice(line, tk->raw_s, tk->raw_e));
        }
    }
    return w;
}

static isize word_codes_fit_text_len(Str run, i32 max_w, i32 fpx) {
    if (!run.data || run.len <= 0 || max_w <= 0) return 0;
    const u8 *p = run.data;
    const u8 *end = run.data + run.len;
    isize best = 0;
    while (p < end) {
        (void)utf8_next(&p, end);
        isize cand = (isize)(p - run.data);
        if (os_text_width(OS_FONT_MONO, fpx, str_slice(run, 0, cand)) > max_w) break;
        best = cand;
    }
    return best;
}

static void word_codes_draw_line_row(NoteUi *ui, NoteTab *tab, Rect row_r, i64 line_idx,
                                     b32 is_active, i32 fpx, i32 pill_pad, i32 pill_gap,
                                     i32 pad_x, u8 *lbuf, WordCodeTok *toks) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;

    if (is_active) {
        draw_rect_fill(c, row_r, th->cur_line_bg);
        draw_rect_fill(c, rect_get_left(row_r, WCOD_CARET_W_MIN), th->accent_bg);
    }

    i64 lstart = 0;
    i64 lread = doc_read_line(&tab->doc, line_idx, lbuf, NOTE_LINE_READ_CAP, &lstart, 0);
    Str line = str_make(lbuf, (isize)lread);
    i32 ntok = word_codes_tokenize_line(line, toks);

    i32 rel_cur = is_active ? (i32)i64_clamp(0, tab->doc.cursor - lstart, lread) : IDX_NONE;
    i32 hscroll = 0;
    i32 inner_w = i32_max(1, row_r.w - pad_x * 2);
    i32 cx_raw = is_active ? word_codes_measure_caret_x(line, toks, ntok, rel_cur, fpx, pill_pad, pill_gap) : 0;
    if (is_active && cx_raw > inner_w - pad_x * 2) hscroll = cx_raw - inner_w / 2;

    OS_FontMetrics fm = os_font_metrics(OS_FONT_MONO, fpx);
    i32 ty = row_r.y + (row_r.h - fm.line_height) / 2;
    i32 x = row_r.x + pad_x - hscroll;
    i32 right_lim = row_r.x + row_r.w - pad_x;
    i32 total_w = word_codes_measure_row_w(line, toks, ntok, fpx, pill_pad, pill_gap);
    Str ell = STR("...");
    b32 overflows = (x + total_w > right_lim) ? 1 : 0;
    i32 ell_w = overflows ? os_text_width(OS_FONT_MONO, fpx, ell) : 0;
    i32 stop_x = overflows ? i32_max(row_r.x + pad_x, right_lim - ell_w) : right_lim;
    b32 clipped_r = 0;

    i32 pill_h = i32_max(WCOD_ROW_H_MIN - 2, row_r.h - 2);
    i32 pill_y = row_r.y + (row_r.h - pill_h) / 2;
    b32 row_hot = ui->f.allow_input && ui_region_contains(row_r, inp->mouse_x, inp->mouse_y);

    i64 del_lo = IDX_NONE;
    i64 del_hi = IDX_NONE;
    i64 jump_off = IDX_NONE;
    i32 caret_x = is_active ? (row_r.x + pad_x - hscroll + cx_raw) : IDX_NONE;

    canvas_push_clip(c, row_r);
    for (i32 i = 0; i < ntok; ++i) {
        const WordCodeTok *tk = &toks[i];
        if (tk->is_tag) {
            Str lbl = str_from_cstr(tk->label);
            i32 pw = os_text_width(OS_FONT_BOLD, fpx, lbl) + pill_pad * 2;
            if (overflows && x + pw > stop_x) {
                clipped_r = 1;
                break;
            }
            Rect pr = rect_make(x, pill_y, pw, pill_h);
            b32 deletable = (tk->raw_e > tk->raw_s && tk->kind != WCOD_TAG_EOL);
            b32 cur_on = is_active && deletable && rel_cur >= tk->raw_s && rel_cur <= tk->raw_e;
            b32 ph = row_hot && ui_region_contains(pr, inp->mouse_x, inp->mouse_y);
            if (ph) {
                if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
                Str tip = deletable ? STR("Click: focus tag \xC2\xB7 Click again or Right/Middle-click: delete")
                                    : STR("End of paragraph");
                note_set_hover_tooltip(app, tip, pr.x + pr.w / 2, row_r.y, 0, ui->now_sec);
                app->anchors.hit_tooltip = 1;
                if (deletable && (inp->btn_pressed[OS_MBTN_RIGHT] || inp->btn_pressed[OS_MBTN_MIDDLE] ||
                                  (inp->btn_pressed[OS_MBTN_LEFT] && cur_on))) {
                    del_lo = lstart + (i64)tk->raw_s;
                    del_hi = lstart + (i64)tk->raw_e;
                } else if (inp->btn_pressed[OS_MBTN_LEFT]) {
                    jump_off = lstart + (i64)tk->raw_s;
                }
            }
            if (pr.x + pr.w > row_r.x && pr.x < stop_x) {
                word_codes_draw_bevel_pill(c, th, pr, lbl, fpx, tk->kind, ph, cur_on);
            }
            x += pw + pill_gap;
        } else {
            Str run = str_slice(line, tk->raw_s, tk->raw_e);
            i32 rw = os_text_width(OS_FONT_MONO, fpx, run);
            if (overflows && x >= stop_x) {
                clipped_r = 1;
                break;
            }
            if (overflows && x + rw > stop_x) {
                isize fit_n = word_codes_fit_text_len(run, stop_x - x, fpx);
                Str fit_run = str_slice(run, 0, fit_n);
                i32 fw = (fit_n > 0) ? os_text_width(OS_FONT_MONO, fpx, fit_run) : 0;
                Rect rr = rect_make(x, row_r.y, i32_max(1, fw), row_r.h);
                if (fit_n > 0 && row_hot && ui_region_contains(rr, inp->mouse_x, inp->mouse_y) &&
                    inp->btn_pressed[OS_MBTN_LEFT]) {
                    isize rel_b = textbox_pos_from_x_style(fit_run, inp->mouse_x - x, OS_FONT_MONO, fpx);
                    jump_off = lstart + (i64)tk->raw_s + (i64)rel_b;
                }
                if (fit_n > 0 && x + fw > row_r.x) {
                    draw_text(c, OS_FONT_MONO, fpx, x, ty, fit_run, is_active ? th->text : th->muted_text);
                }
                x += fw;
                clipped_r = 1;
                break;
            }
            Rect rr = rect_make(x, row_r.y, i32_max(1, rw), row_r.h);
            if (row_hot && ui_region_contains(rr, inp->mouse_x, inp->mouse_y) &&
                inp->btn_pressed[OS_MBTN_LEFT]) {
                isize rel_b = textbox_pos_from_x_style(run, inp->mouse_x - x, OS_FONT_MONO, fpx);
                jump_off = lstart + (i64)tk->raw_s + (i64)rel_b;
            }
            if (x + rw > row_r.x && x < stop_x) {
                draw_text(c, OS_FONT_MONO, fpx, x, ty, run, is_active ? th->text : th->muted_text);
            }
            x += rw;
        }
    }
    if (clipped_r && ell_w > 0 && right_lim - ell_w >= row_r.x) {
        i32 ex = i32_clamp(row_r.x + pad_x, x, right_lim - ell_w);
        draw_text(c, OS_FONT_MONO, fpx, ex, ty, ell, th->muted_text);
    }

    if (is_active && caret_x >= row_r.x && caret_x <= (clipped_r ? stop_x : right_lim)) {
        i32 cw = i32_max(WCOD_CARET_W_MIN, ui_sc(ui->f.scale, (f32)WCOD_CARET_W_MIN, WCOD_CARET_W_MIN));
        draw_rect_fill(c, rect_make(caret_x, row_r.y + 1, cw, i32_max(2, row_r.h - 2)), th->caret);
    }
    canvas_pop_clip(c);

    if (del_lo >= 0 && del_hi > del_lo) {
        if (word_fmt_replace_range(tab, del_lo, del_hi, STR_EMPTY, del_lo, del_lo, 0, ui->now_sec)) {
            tab->max_scroll_valid = 0;
            app->fast_paint.valid = 0;
            app->focus = FOCUS_EDITOR;
            note_app_ensure_cursor_visible(app, tab);
            note_app_refresh_tab_meta(app, tab);
            note_app_sync_window_title(app);
            *ui->f.needs_redraw = 1;
        }
    } else if (jump_off >= 0) {
        doc_move_cursor(&tab->doc, jump_off, 0);
        note_app_ensure_cursor_visible(app, tab);
        app->focus = FOCUS_EDITOR;
        app->fast_paint.valid = 0;
        *ui->f.needs_redraw = 1;
    }
}

void note_word_draw_reveal_codes(NoteUi *ui, Rect dock_r) {
    if (!ui || !ui->app || dock_r.w <= 0 || dock_r.h <= 0) return;
    NoteApp *app = ui->app;
    NoteTab *tab = note_app_active_tab(app);
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    note_surface_begin(c, NOTE_WT_DOCK_PANEL, STR("reveal_codes"), dock_r, UI_WF_ALLOW_TEXT_CLIP);
    draw_rect_fill(c, dock_r, th->bar_bg);
    draw_rect_fill(c, rect_get_top(dock_r, 1), th->bar_border);

    Rect body = rect_make(dock_r.x, dock_r.y + 1, dock_r.w, i32_max(1, dock_r.h - 1));
    Rect hdr = {0};
    if (note_word_draw_dock_hdr(ui, &body, WCOD_HDR_H_DP, WCOD_HDR_H_MIN,
                                WCOD_CLOSE_W_DP, WCOD_CLOSE_W_MIN,
                                STR("Close Reveal Codes (Alt+F3)"), 0, &hdr)) {
        app->show_reveal_codes = 0;
    }

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 pad_x = ui_sc(z, WCOD_PAD_X_DP, WCOD_PAD_X_MIN);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_BOLD, f11);
    i32 hy = hdr.y + (hdr.h - fm11.line_height) / 2;

    canvas_push_clip(c, hdr);
    i32 hx = hdr.x + pad_x;
    hx += draw_text(c, OS_FONT_BOLD, f11, hx, hy, STR("Reveal Codes"), th->text) + pad_x;
    if (tab && !tab->is_diff && !tab->doc.is_binary) {
        i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
        i64 cur_col = doc_col_from_offset(&tab->doc, tab->doc.cursor);
        Str meta = str_fmt(&app->frame, "Line %lld \xC2\xB7 Col %lld", cur_ln + 1, cur_col + 1);
        draw_text(c, OS_FONT_REGULAR, f11, hx, hy, meta, th->muted_text);
    }
    canvas_pop_clip(c);

    if (!tab || tab->is_diff || tab->doc.is_binary || body.h < WCOD_ROW_H_MIN) {
        note_surface_end(c);
        return;
    }

    i64 total = doc_total_lines(&tab->doc);
    i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    i32 row_h = i32_max(WCOD_ROW_H_MIN, body.h / WCOD_CTX_LINES);
    i32 pill_pad = ui_sc(z, (f32)WCOD_PILL_PAD_X, WCOD_PILL_PAD_X);
    i32 pill_gap = ui_sc(z, (f32)WCOD_PILL_GAP_X, WCOD_PILL_GAP_X);

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    WordCodeTok *toks = arena_push_raw(scratch.arena, WordCodeTok, WCOD_MAX_TOKS);

    for (i32 slot = -1; slot <= 1; ++slot) {
        Rect rr = rect_cut_top(&body, (slot == 1) ? body.h : row_h);
        if (rr.h <= 0) break;
        i64 li = cur_ln + (i64)slot;
        if (li < 0 || li >= total) continue;
        word_codes_draw_line_row(ui, tab, rr, li, slot == 0, f11, pill_pad, pill_gap, pad_x, lbuf, toks);
    }

    scratch_end(scratch);
    note_surface_end(c);
}
