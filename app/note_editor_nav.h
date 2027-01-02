#pragma once

/*
 * app/note_editor_nav.h — Visual-Line Arrow Navigation & Wrap-Aware Viewport Sync (Pure C11).
 *
 * Included by app/note_views.c right after app/note_editor_view.h.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NE_NAV_BOT_PAD_ROWS = 4,
};

static i32 editor_compute_wrap_w(const NoteApp *app, const NoteTab *tab) {
    f32 z = note_app_effective_scale(app);
    i32 fpx = editor_font_px(app);
    i32 sb_w = ui_sc(z, app->tw.sbar_w, NE_VBAR_MIN_W);
    i32 ed_w = (app->anchors.editor_rect.w > 0) ? app->anchors.editor_rect.w : app->tw.default_win_w;
    i32 avail_w = i32_max(1, ed_w - sb_w);
    b32 allow_mm = (tab && !tab->word_mode && !tab->hex_mode && !tab->is_diff && !tab->doc.is_binary &&
                    tab->view_id != VIEW_TABLE && tab->view_id != VIEW_BIN_INFO &&
                    tab->view_id != VIEW_WORD && tab->view_id != VIEW_HEX &&
                    tab->view_id != VIEW_DIFF) ? 1 : 0;
    if (allow_mm && app->show_minimap && avail_w >= ui_sc(z, NMM_MIN_VIEW_DP, NMM_MIN_VIEW_MIN)) {
        i32 mm_w = i32_min(ui_sc(z, NMM_WIDTH_DP, NMM_WIDTH_MIN), avail_w / NMM_MAX_WIDTH_DIV);
        avail_w = i32_max(1, avail_w - mm_w);
    }
    i32 gutter_w = editor_gutter_width(app, tab);
    i32 text_pad_x = editor_text_pad_x(app);
    if (note_word_is_page_mode(tab)) {
        NoteWordPageGeom g = note_word_calc_page_geom(app, tab, 0, avail_w, gutter_w, editor_line_height_for(app, tab));
        return i32_max(NE_WRAP_MIN_W, g.text_w - text_pad_x * 2);
    }
    i32 margin_x = editor_margin_px(app, tab, avail_w, fpx, gutter_w);
    i32 page_w = (margin_x > 0) ? i32_max(1, avail_w - margin_x * 2) : avail_w;
    Rect page_r = { 0, 0, page_w, 0 };
    note_word_apply_page_margins(app, tab, &page_r);
    return i32_max(NE_WRAP_MIN_W, i32_max(1, page_r.w - gutter_w) - text_pad_x * 2);
}

static i32 editor_nav_wrap_line_at(const NoteApp *app, const NoteTab *tab, i64 line_idx, Str lstr,
                                   i32 lh, i32 fpx, f32 dpi, i32 eff_tw, i32 wrap_w,
                                   NoteWrapSeg *segs, MdLineInfo *out_inf) {
    MdLineInfo inf;
    mem_zero(&inf, sizeof(inf));
    inf.kind = MD_ROW_RAW;
    inf.row_h = lh;
    b32 wrap = note_tab_effective_word_wrap(app, tab);
    b32 md_wy = ((tab->lang == SYN_LANG_MARKDOWN || tab->word_mode) && tab->md_wysiwyg) ? 1 : 0;
    if (md_wy) {
        MdFenceState fs;
        md_scan_fence_state_before(&tab->doc, line_idx, &fs);
        inf = md_classify_line((NoteApp *)app, tab, line_idx, lstr, 0, &fs, lh, fpx, dpi, wrap_w);
        if (out_inf) *out_inf = inf;
        return i32_max(1, md_wrap_line_segs(lstr, &inf, wrap, fpx, dpi,
                                            eff_tw, wrap_w, segs, NOTE_WRAP_MAX_SEGS));
    }
    if (out_inf) *out_inf = inf;
    if (wrap) {
        return i32_max(1, note_wrap_line(lstr, editor_tab_font_style(tab), fpx, eff_tw, wrap_w,
                                         segs, NOTE_WRAP_MAX_SEGS));
    }
    segs[0].start = 0;
    segs[0].end = (i32)lstr.len;
    segs[0].width_px = 0;
    return 1;
}

static i32 editor_nav_wrap_active_line(const NoteApp *app, const NoteTab *tab, Str lstr,
                                       i32 lh, i32 fpx, f32 dpi, i32 eff_tw, i32 wrap_w,
                                       NoteWrapSeg *segs) {
    i64 cur_ln = tab ? doc_line_from_offset(&tab->doc, tab->doc.cursor) : 0;
    return editor_nav_wrap_line_at(app, tab, cur_ln, lstr, lh, fpx, dpi, eff_tw, wrap_w, segs, 0);
}

static i32 editor_nav_find_subrow(const NoteWrapSeg *segs, i32 nseg, i32 rel_cur) {
    for (i32 si = 0; si < nseg; ++si) {
        if (rel_cur >= segs[si].start && (rel_cur < segs[si].end || si == nseg - 1)) {
            return si;
        }
    }
    return 0;
}

static i32 editor_nav_read_wrap_line(const NoteApp *app, const NoteTab *tab, i64 line_idx,
                                     u8 *lbuf, i32 lh, i32 fpx, f32 dpi, i32 eff_tw, i32 wrap_w,
                                     NoteWrapSeg *segs, i64 *out_lstart, Str *out_str, MdLineInfo *out_inf) {
    i64 lstart = 0;
    i64 lread = doc_read_line(&tab->doc, line_idx, lbuf, NOTE_LINE_READ_CAP, &lstart, 0);
    Str lstr = str_make(lbuf, (isize)lread);
    if (out_lstart) *out_lstart = lstart;
    if (out_str) *out_str = lstr;
    return editor_nav_wrap_line_at(app, tab, line_idx, lstr, lh, fpx, dpi, eff_tw, wrap_w, segs, out_inf);
}

static i64 editor_nav_step_visible_line(const NoteTab *tab, i64 from_ln, i32 dir, i64 total_lines) {
    if (total_lines <= 0) return 0;
    i64 max_ln = total_lines - 1;
    i64 cand = from_ln + (i64)dir;
    if (cand < 0) return 0;
    if (cand > max_ln) return from_ln;
    if (!note_fold_line_is_hidden(tab, cand)) return cand;
    if (dir > 0) {
        i64 vis = note_fold_next_visible_line(tab, cand, 1);
        return (vis > from_ln) ? vis : from_ln;
    }
    i64 vis = note_fold_next_visible_line(tab, cand, -1);
    return (vis < from_ln) ? vis : from_ln;
}

typedef struct {
    f32          dpi;
    i32          fpx;
    i32          lh;
    i32          eff_tw;
    i32          wrap_w;
    u8          *lbuf;
    NoteWrapSeg *segs;
    i64          line_idx;
    i64          lstart;
    Str          lstr;
    MdLineInfo   inf;
    i32          nseg;
    i32          rel_cur;
    i32          cur_sub;
} EditorNavLineCtx;

static void editor_nav_prepare_cur_line(const NoteApp *app, const NoteTab *tab,
                                        Arena *a, EditorNavLineCtx *out) {
    mem_zero(out, sizeof(*out));
    out->dpi = editor_dpi(app);
    out->fpx = editor_font_px(app);
    out->lh = editor_line_height_for(app, tab);
    out->eff_tw = note_tab_effective_tab_width(app, tab);
    out->wrap_w = editor_compute_wrap_w(app, tab);
    out->lbuf = arena_push_raw(a, u8, NOTE_LINE_READ_CAP);
    out->segs = arena_push_raw(a, NoteWrapSeg, NOTE_WRAP_MAX_SEGS);
    out->line_idx = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    out->nseg = editor_nav_read_wrap_line(app, tab, out->line_idx, out->lbuf, out->lh, out->fpx,
                                          out->dpi, out->eff_tw, out->wrap_w, out->segs,
                                          &out->lstart, &out->lstr, &out->inf);
    out->rel_cur = (i32)i64_clamp(0, tab->doc.cursor - out->lstart, (i64)out->lstr.len);
    out->cur_sub = editor_nav_find_subrow(out->segs, out->nseg, out->rel_cur);
}

static void editor_move_vertical_visual(const NoteApp *app, NoteTab *tab,
                                        i32 delta_rows, b32 extend_sel) {
    if (!app || !tab || delta_rows == 0) return;
    i64 total_lines = doc_total_lines(&tab->doc);
    if (total_lines <= 0) return;

    ArenaTemp scratch = scratch_begin(0, 0);
    EditorNavLineCtx nc;
    editor_nav_prepare_cur_line(app, tab, scratch.arena, &nc);
    OS_FontStyle fstyle = editor_tab_font_style(tab);
    i32 cur_x = md_nav_x_for_byte(&nc.inf, nc.lstr, nc.segs[nc.cur_sub].start, nc.segs[nc.cur_sub].end,
                                  nc.rel_cur, fstyle, nc.fpx, nc.dpi, nc.eff_tw);
    if (tab->preferred_x_px < 0 || (tab->preferred_x_px == 0 && cur_x > 0)) {
        tab->preferred_x_px = cur_x;
    }

    i64 dst_ln = nc.line_idx;
    i32 dst_sub = nc.cur_sub;
    i32 dst_nseg = nc.nseg;
    i64 dst_lstart = nc.lstart;
    Str dst_str = nc.lstr;
    MdLineInfo dst_inf = nc.inf;

    b32 wrap = note_tab_effective_word_wrap(app, tab);
    if (!wrap) {
        i32 dir = (delta_rows > 0) ? 1 : -1;
        i32 steps = (delta_rows > 0) ? delta_rows : -delta_rows;
        for (i32 s = 0; s < steps; ++s) {
            i64 next_ln = editor_nav_step_visible_line(tab, dst_ln, dir, total_lines);
            if (next_ln == dst_ln) break;
            dst_ln = next_ln;
        }
        dst_sub = 0;
        if (dst_ln != nc.line_idx) {
            dst_nseg = editor_nav_read_wrap_line(app, tab, dst_ln, nc.lbuf, nc.lh, nc.fpx, nc.dpi, nc.eff_tw,
                                                 nc.wrap_w, nc.segs, &dst_lstart, &dst_str, &dst_inf);
        }
    } else if (delta_rows > 0) {
        i32 rem = delta_rows;
        while (rem > 0) {
            i32 avail = (dst_nseg - 1) - dst_sub;
            if (avail >= rem) {
                dst_sub += rem;
                rem = 0;
            } else {
                rem -= avail;
                i64 next_ln = editor_nav_step_visible_line(tab, dst_ln, 1, total_lines);
                if (next_ln == dst_ln) {
                    dst_sub = dst_nseg - 1;
                    break;
                }
                dst_ln = next_ln;
                dst_nseg = editor_nav_read_wrap_line(app, tab, dst_ln, nc.lbuf, nc.lh, nc.fpx, nc.dpi, nc.eff_tw,
                                                     nc.wrap_w, nc.segs, &dst_lstart, &dst_str, &dst_inf);
                dst_sub = 0;
                rem--;
            }
        }
    } else {
        i32 rem = -delta_rows;
        while (rem > 0) {
            if (dst_sub >= rem) {
                dst_sub -= rem;
                rem = 0;
            } else {
                rem -= dst_sub;
                i64 next_ln = editor_nav_step_visible_line(tab, dst_ln, -1, total_lines);
                if (next_ln == dst_ln) {
                    dst_sub = 0;
                    break;
                }
                dst_ln = next_ln;
                dst_nseg = editor_nav_read_wrap_line(app, tab, dst_ln, nc.lbuf, nc.lh, nc.fpx, nc.dpi, nc.eff_tw,
                                                     nc.wrap_w, nc.segs, &dst_lstart, &dst_str, &dst_inf);
                dst_sub = i32_max(0, dst_nseg - 1);
                rem--;
            }
        }
    }

    dst_sub = i32_clamp(0, dst_sub, i32_max(0, dst_nseg - 1));
    isize seg_s = (isize)nc.segs[dst_sub].start;
    isize seg_e = (isize)nc.segs[dst_sub].end;
    isize hit = md_nav_byte_for_x(&dst_inf, dst_str, (i32)seg_s, (i32)seg_e,
                                  tab->preferred_x_px, fstyle, nc.fpx, nc.dpi, nc.eff_tw);
    /* Soft-wrap boundary guard: keep caret on dst_sub rather than wrapping onto dst_sub + 1 */
    if (dst_sub + 1 < dst_nseg && hit >= seg_e && seg_e > seg_s) {
        hit = seg_e - 1;
        while (hit > seg_s && (dst_str.data[hit] & UTF8_CONT_MASK) == UTF8_CONT_TAG) {
            hit--;
        }
    }
    doc_move_cursor(&tab->doc, dst_lstart + (i64)hit, extend_sel);
    scratch_end(scratch);
}

static void editor_move_home_end(const NoteApp *app, NoteTab *tab,
                                 b32 is_end, b32 extend_sel, b32 read_only) {
    if (!app || !tab || doc_total_lines(&tab->doc) <= 0) return;
    b32 wrap = note_tab_effective_word_wrap(app, tab);
    b32 md_wy = ((tab->lang == SYN_LANG_MARKDOWN || tab->word_mode) && tab->md_wysiwyg) ? 1 : 0;
    if (!wrap && !md_wy) {
        if (is_end) doc_move_end(&tab->doc, extend_sel);
        else doc_move_home(&tab->doc, extend_sel);
        tab->preferred_x_px = IDX_NONE;
        return;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    EditorNavLineCtx nc;
    editor_nav_prepare_cur_line(app, tab, scratch.arena, &nc);

    if (!is_end) {
        if (wrap && nc.nseg > 1 && nc.cur_sub > 0) {
            i32 dst_rel = (nc.rel_cur != nc.segs[nc.cur_sub].start) ? nc.segs[nc.cur_sub].start : nc.segs[0].start;
            doc_move_cursor(&tab->doc, nc.lstart + (i64)dst_rel, extend_sel);
        } else if (md_wy && nc.inf.marker_len > 0) {
            i32 vis_start = i32_clamp(0, nc.inf.marker_len, (i32)nc.lstr.len);
            i64 dst = (nc.rel_cur == vis_start && !read_only && !extend_sel)
                          ? nc.lstart : (nc.lstart + (i64)vis_start);
            doc_move_cursor(&tab->doc, dst, extend_sel);
        } else {
            doc_move_home(&tab->doc, extend_sel);
        }
    } else {
        if (wrap && nc.nseg > 1 && nc.cur_sub + 1 < nc.nseg) {
            i32 seg_s = nc.segs[nc.cur_sub].start;
            i32 vis_end = nc.segs[nc.cur_sub].end;
            if (vis_end > seg_s) {
                vis_end--;
                while (vis_end > seg_s && (nc.lstr.data[vis_end] & UTF8_CONT_MASK) == UTF8_CONT_TAG) {
                    vis_end--;
                }
            }
            if (nc.rel_cur < vis_end) doc_move_cursor(&tab->doc, nc.lstart + (i64)vis_end, extend_sel);
            else doc_move_end(&tab->doc, extend_sel);
        } else {
            doc_move_end(&tab->doc, extend_sel);
        }
    }
    tab->preferred_x_px = IDX_NONE;
    scratch_end(scratch);
}

static i32 editor_nav_line_metrics(NoteApp *app, const NoteTab *tab, i64 li,
                                   b32 is_active, MdFenceState *io_fs, u8 *lbuf,
                                   NoteWrapSeg *segs, i32 lh, i32 fpx, f32 dpi,
                                   i32 eff_tw, i32 wrap_w,
                                   i32 *out_row_h, i32 *out_pad_top, i32 *out_pad_bot) {
    if (out_pad_top) *out_pad_top = 0;
    if (out_pad_bot) *out_pad_bot = 0;
    b32 wrap = note_tab_effective_word_wrap(app, tab);
    b32 md_wy = ((tab->lang == SYN_LANG_MARKDOWN || tab->word_mode) && tab->md_wysiwyg) ? 1 : 0;
    if (!md_wy && !wrap) {
        if (out_row_h) *out_row_h = lh;
        return 1;
    }
    i64 lr = doc_read_line(&tab->doc, li, lbuf, NOTE_LINE_READ_CAP, 0, 0);
    Str ls = str_make(lbuf, (isize)lr);
    (void)is_active;
    if (md_wy) {
        MdLineInfo inf = md_classify_line(app, tab, li, ls, 0, io_fs,
                                          lh, fpx, dpi, wrap_w);
        i32 nseg = md_wrap_and_pad_line(&tab->doc, li, ls, &inf, wrap, fpx, dpi,
                                        eff_tw, wrap_w, segs, NOTE_WRAP_MAX_SEGS);
        if (out_row_h) *out_row_h = i32_max(1, inf.row_h);
        if (out_pad_top) *out_pad_top = inf.pad_top;
        if (out_pad_bot) *out_pad_bot = inf.pad_bot;
        return nseg;
    }
    if (out_row_h) *out_row_h = lh;
    return i32_max(1, note_wrap_line(ls, editor_tab_font_style(tab), fpx, eff_tw, wrap_w,
                                     segs, NOTE_WRAP_MAX_SEGS));
}

static void editor_ensure_cursor_visible_visual(NoteApp *app, NoteTab *tab, i64 cur_ln) {
    if (note_word_is_page_mode(tab)) return;
    f32 dpi = editor_dpi(app);
    i32 fpx = editor_font_px(app);
    i32 lh = editor_line_height_for(app, tab);
    i32 eff_tw = note_tab_effective_tab_width(app, tab);
    i32 wrap_w = editor_compute_wrap_w(app, tab);
    i32 text_pad_y = editor_text_pad_y(app);
    i32 sb_w = ui_sc(note_app_effective_scale(app), app->tw.sbar_w, NE_VBAR_MIN_W);
    i32 ed_h = (app->anchors.editor_rect.h > 0) ? app->anchors.editor_rect.h : app->tw.default_win_h;
    b32 wrap = note_tab_effective_word_wrap(app, tab);
    b32 hbar_likely = (!wrap && ed_h > sb_w * 2 &&
                       (tab->scroll_x > 0 || tab->max_vis_line_px > wrap_w)) ? 1 : 0;
    i32 view_h = i32_max(lh, ed_h - text_pad_y - (hbar_likely ? sb_w : 0));
    i32 bot_pad = (view_h >= lh * NE_NAV_BOT_PAD_ROWS) ? lh : 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    NoteWrapSeg *segs = arena_push_raw(scratch.arena, NoteWrapSeg, NOTE_WRAP_MAX_SEGS);

    i32 cur_sub = 0;
    if (wrap) {
        i64 lstart = 0;
        i64 lread = doc_read_line(&tab->doc, cur_ln, lbuf, NOTE_LINE_READ_CAP, &lstart, 0);
        Str lstr = str_make(lbuf, (isize)lread);
        i32 nseg = editor_nav_wrap_line_at(app, tab, cur_ln, lstr, lh, fpx, dpi, eff_tw, wrap_w, segs, 0);
        i32 rel_cur = (i32)i64_clamp(0, tab->doc.cursor - lstart, lread);
        cur_sub = editor_nav_find_subrow(segs, nseg, rel_cur);
    }

    i32 top_sub = wrap ? i32_max(0, tab->top_subrow) : 0;
    if (cur_ln < tab->top_line || (cur_ln == tab->top_line && cur_sub < top_sub)) {
        tab->top_line = cur_ln;
        tab->top_subrow = wrap ? cur_sub : 0;
        tab->scroll_px_off = 0.0f;
        tab->scroll_rem_px = 0.0f;
        tab->scroll_vel_px = 0.0f;
        scratch_end(scratch);
        return;
    }

    b32 md_wy = ((tab->lang == SYN_LANG_MARKDOWN || tab->word_mode) && tab->md_wysiwyg) ? 1 : 0;
    MdFenceState fs;
    md_fence_state_reset(&fs);
    if (md_wy) md_scan_fence_state_before(&tab->doc, tab->top_line, &fs);

    i32 y = -(i32)(tab->scroll_px_off + NE_HALF_ROUND);
    i32 cur_y = 0;
    i32 cur_h = lh;
    b32 reached = 0;

    for (i64 li = tab->top_line; li <= cur_ln && y <= view_h; ++li) {
        if (note_fold_line_is_hidden(tab, li)) continue;
        i32 row_h = lh;
        i32 pad_top = 0;
        i32 pad_bot = 0;
        i32 lcnt = editor_nav_line_metrics(app, tab, li, 0, &fs, lbuf, segs,
                                           lh, fpx, dpi, eff_tw, wrap_w,
                                           &row_h, &pad_top, &pad_bot);
        i32 s0 = (li == tab->top_line) ? top_sub : 0;
        if (s0 >= lcnt) s0 = i32_max(0, lcnt - 1);
        for (i32 si = s0; si < lcnt; ++si) {
            i32 sh = editor_subrow_h(row_h, pad_top, pad_bot, si, lcnt);
            if (li == cur_ln && si == cur_sub) {
                cur_y = y;
                cur_h = sh;
                reached = 1;
                break;
            }
            y += sh;
        }
        if (reached) break;
    }
    scratch_end(scratch);

    if (reached && cur_y < 0) {
        tab->top_line = cur_ln;
        tab->top_subrow = wrap ? cur_sub : 0;
        tab->scroll_px_off = 0.0f;
        tab->scroll_rem_px = 0.0f;
        tab->scroll_vel_px = 0.0f;
        return;
    }

    if (!reached || cur_y + cur_h > view_h) {
        i64 new_top_ln = cur_ln;
        i32 new_top_sub = cur_sub;
        editor_walk_back_px(app, tab, cur_ln, cur_sub, cur_ln, i32_max(1, view_h - bot_pad),
                            lh, fpx, dpi, wrap_w, eff_tw, &new_top_ln, &new_top_sub);
        tab->top_line = new_top_ln;
        tab->top_subrow = wrap ? new_top_sub : 0;
        tab->scroll_px_off = 0.0f;
        tab->scroll_rem_px = 0.0f;
        tab->scroll_vel_px = 0.0f;
    }
}
