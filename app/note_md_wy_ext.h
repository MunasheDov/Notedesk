#pragma once

/*
 * app/note_md_wy_ext.h — Non-Reflowing WYSIWYG Caret, Selection, Calm Inline Code Color,
 *                        and Rich Markdown Table Cell Rendering (Checkboxes + Inline Code).
 *
 * Included by app/note_md_wysiwyg.h right before app/note_md_edit.h.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, zero verify-ui violations.
 */

enum {
    MD_WY_CODE_DK_R      = 235,
    MD_WY_CODE_DK_G      = 168,
    MD_WY_CODE_DK_B      = 102,
    MD_WY_CODE_LT_R      = 178,
    MD_WY_CODE_LT_G      = 84,
    MD_WY_CODE_LT_B      = 24,
    MD_WY_SEL_TINT_ALPHA = 96,
    MD_WY_TBL_INLINE_MAX = 512,
};

static Color md_inline_code_color(const ThemePalette *th) {
    b32 is_dark = (!th || ((i32)th->bg.r + (i32)th->bg.g + (i32)th->bg.b) < MD_LUMA_LIGHT) ? 1 : 0;
    return is_dark ? rgba(MD_WY_CODE_DK_R, MD_WY_CODE_DK_G, MD_WY_CODE_DK_B, RGBA_MAX)
                   : rgba(MD_WY_CODE_LT_R, MD_WY_CODE_LT_G, MD_WY_CODE_LT_B, RGBA_MAX);
}

/* ---- Exact WYSIWYG Caret Measurement, Rendering & Vertical Nav ---- */

static i32 md_visual_caret_x(const ThemePalette *th, Str seg, i32 tx, i32 row_y, i32 row_h,
                             OS_FontStyle st, i32 use_px, f32 dpi, i32 tab_w, isize byte_off) {
    if (!seg.data || seg.len <= 0 || byte_off <= 0) return tx;
    isize clamped = isize_clamp(0, byte_off, seg.len);
    MdLinkHit q;
    mem_zero(&q, sizeof(q));
    q.span_q.active = 1;
    q.span_q.q_lo = clamped;
    q.span_q.q_hi = seg.len + 1;
    i32 end_x = md_draw_inline_runs(0, th, seg, tx, row_y, row_y, row_h, st, use_px, dpi, tab_w,
                                    rgba(0, 0, 0, 0), DECO_NONE, 0, 0u, 0, &q);
    return q.span_q.has_lo ? q.span_q.x0 : end_x;
}

static void md_wy_draw_caret(NoteApp *app, const NoteTab *tab, SwCanvas *c, const ThemePalette *th,
                             const OS_Input *inp, const VisRowInfo *vr, Str lstr, Rect text_r,
                             i32 base_x, i32 text_pad_x, i32 lh, i32 fpx, f32 dpi,
                             i32 eff_tab_w, i32 caret_w) {
    if (!app || !tab || !c || !th || !inp || !vr) return;
    if (app->focus != FOCUS_EDITOR || app->popover != POP_NONE || !inp->focused) return;
    i64 rel_cur = tab->doc.cursor - vr->line_doc_start;
    b32 on_seg = (vr->subrow == 0 && rel_cur >= 0 && rel_cur < (i64)vr->seg_start) ||
                 (rel_cur >= (i64)vr->seg_start && rel_cur < (i64)vr->seg_end) ||
                 (vr->is_last_subrow && rel_cur == (i64)vr->seg_end);
    if (!on_seg) return;

    i32 card_x = md_fence_card_x(text_r, text_pad_x, 0);
    if (vr->md_kind == MD_ROW_TABLE_HDR || vr->md_kind == MD_ROW_TABLE_SEP || vr->md_kind == MD_ROW_TABLE_ROW) {
        if (md_tbl_is_active(tab)) return;
        i32 ch = i32_clamp(NE_CARET_MIN_H, vr->row_h, lh);
        note_ime_draw_and_spot(app, c, th, inp, OS_FONT_REGULAR, fpx, card_x,
                               vr->y + (vr->row_h - ch) / 2, ch, text_r, caret_w, th->bg);
        return;
    }
    if (vr->md_kind == MD_ROW_FENCE_BODY) {
        i32 code_x = card_x + ui_sc(dpi, (f32)MD_CODE_PAD_X, MD_CODE_PAD_MIN) - (app->word_wrap ? 0 : tab->scroll_x);
        i32 body_y = vr->y + vr->md_pad_top;
        i32 b_off = i32_clamp(vr->seg_start, (i32)rel_cur, vr->seg_end);
        i32 cx = code_x + note_measure_span_px(lstr, vr->seg_start, b_off, 0, OS_FONT_CODE, fpx, eff_tab_w);
        Color card_bg = md_blend_color(th->bg, th->bar_bg, MD_BLEND_CARD_PCT);
        note_ime_draw_and_spot(app, c, th, inp, OS_FONT_CODE, fpx, cx, body_y, lh, text_r, caret_w, card_bg);
        return;
    }
    if (vr->md_kind == MD_ROW_FENCE_OPEN || vr->md_kind == MD_ROW_FENCE_CLOSE ||
        vr->md_kind == MD_ROW_HR || vr->md_kind == MD_ROW_IMAGE ||
        vr->md_kind == MD_ROW_PAGE_BREAK || vr->md_kind == MD_ROW_DIRECTIVE) {
        i32 ch = i32_clamp(NE_CARET_MIN_H, vr->row_h, lh);
        i32 cy = (vr->md_kind == MD_ROW_IMAGE) ? (vr->y + ui_sc(dpi, (f32)MD_PAD_SM, MD_PAD_XS))
                                               : (vr->y + (vr->row_h - ch) / 2);
        note_ime_draw_and_spot(app, c, th, inp, OS_FONT_REGULAR, fpx, card_x, cy, ch, text_r, caret_w, th->bg);
        return;
    }
    i32 content_y = vr->y + vr->md_pad_top;
    i32 content_h = i32_max(1, vr->row_h - vr->md_pad_top - vr->md_pad_bot);
    i32 rule_extra = (vr->md_kind == MD_ROW_HEADING && vr->md_level <= MD_H_RULE_LEVEL)
                         ? ui_sc(dpi, (f32)MD_PAD_SM, MD_PAD_XS) : 0;
    i32 hl_h = i32_max(1, content_h - rule_extra);
    i32 tx = base_x;
    i32 use_px = fpx;
    OS_FontStyle st = OS_FONT_REGULAR;
    md_row_inline_layout(vr, lstr, text_r, base_x, text_pad_x, app->word_wrap ? 0 : tab->scroll_x,
                         fpx, dpi, eff_tab_w, &tx, &st, &use_px);
    Str seg = str_slice(lstr, vr->seg_start, vr->seg_end);
    isize seg_off = (rel_cur > (i64)vr->seg_start)
                        ? isize_min((isize)(rel_cur - (i64)vr->seg_start), seg.len)
                        : 0;
    i32 cx = md_visual_caret_x(th, seg, tx, content_y, hl_h, st, use_px, dpi, eff_tab_w, seg_off);
    Color bg_c = (vr->md_kind == MD_ROW_QUOTE) ? md_blend_color(th->bg, th->bar_bg, MD_BLEND_QUOTE_PCT) : th->bg;
    note_ime_draw_and_spot(app, c, th, inp, st, use_px, cx, content_y, hl_h, text_r, caret_w, bg_c);
}

static i32 md_nav_x_for_byte(const MdLineInfo *inf, Str lstr, i32 seg_start, i32 seg_end,
                             i32 rel_cur, i32 fpx, f32 dpi, i32 eff_tw) {
    i32 clamped = i32_clamp(seg_start, rel_cur, seg_end);
    if (!inf || inf->kind == MD_ROW_RAW) {
        return note_measure_span_px(lstr, seg_start, clamped, 0, OS_FONT_MONO, fpx, eff_tw);
    }
    if (inf->kind == MD_ROW_FENCE_BODY) {
        return note_measure_span_px(lstr, seg_start, clamped, 0, OS_FONT_CODE, fpx, eff_tw);
    }
    if (inf->kind == MD_ROW_PARAGRAPH || inf->kind == MD_ROW_HEADING || inf->kind == MD_ROW_QUOTE ||
        inf->kind == MD_ROW_LIST || inf->kind == MD_ROW_TASK_UNCHECKED || inf->kind == MD_ROW_TASK_CHECKED) {
        OS_FontStyle st = (inf->kind == MD_ROW_HEADING) ? OS_FONT_BOLD : OS_FONT_REGULAR;
        i32 use_px = (inf->kind == MD_ROW_HEADING) ? md_heading_font_px(fpx, dpi, inf->level) : fpx;
        return md_visual_caret_x(0, str_slice(lstr, seg_start, seg_end), 0, 0, i32_max(1, inf->row_h),
                                 st, use_px, dpi, eff_tw, (isize)(clamped - seg_start));
    }
    return note_measure_span_px(lstr, seg_start, clamped, 0, OS_FONT_MONO, fpx, eff_tw);
}

static isize md_nav_byte_for_x(const MdLineInfo *inf, Str lstr, i32 seg_start, i32 seg_end,
                               i32 x_px, i32 fpx, f32 dpi, i32 eff_tw) {
    if (!inf || inf->kind == MD_ROW_RAW) {
        return note_byte_from_x_px(lstr, seg_start, seg_end, x_px, OS_FONT_MONO, fpx, eff_tw);
    }
    if (inf->kind == MD_ROW_FENCE_BODY) {
        return note_byte_from_x_px(lstr, seg_start, seg_end, x_px, OS_FONT_CODE, fpx, eff_tw);
    }
    if (inf->kind == MD_ROW_PARAGRAPH || inf->kind == MD_ROW_HEADING || inf->kind == MD_ROW_QUOTE ||
        inf->kind == MD_ROW_LIST || inf->kind == MD_ROW_TASK_UNCHECKED || inf->kind == MD_ROW_TASK_CHECKED) {
        if (x_px <= 0) return (isize)seg_start;
        OS_FontStyle st = (inf->kind == MD_ROW_HEADING) ? OS_FONT_BOLD : OS_FONT_REGULAR;
        i32 use_px = (inf->kind == MD_ROW_HEADING) ? md_heading_font_px(fpx, dpi, inf->level) : fpx;
        MdLinkHit q;
        mem_zero(&q, sizeof(q));
        q.want_offset = 1;
        q.target_x_26_6 = x_px * (1 << OS_FONT_ADV_SHIFT);
        (void)md_draw_inline_runs(0, 0, str_slice(lstr, seg_start, seg_end), 0, 0, 0, i32_max(1, inf->row_h),
                                  st, use_px, dpi, eff_tw, rgba(0, 0, 0, 0), DECO_NONE, 0, 0u, 0, &q);
        return (isize)seg_start + q.hit_byte;
    }
    return note_byte_from_x_px(lstr, seg_start, seg_end, x_px, OS_FONT_MONO, fpx, eff_tw);
}

/* ---- WYSIWYG Selection Highlights (Fenced Code Blocks & Inline Prose) ---- */

static b32 md_wy_draw_sel_span_style(SwCanvas *c, const ThemePalette *th, Str lstr,
                                     i64 line_doc_start, i32 seg_start, i32 seg_end,
                                     b32 is_last_subrow, i64 slo, i64 shi,
                                     i32 base_x, i32 row_y, i32 lh,
                                     OS_FontStyle font_st, i32 fpx, i32 eff_tab_w) {
    if (shi <= slo) return 0;
    i64 row_lo = line_doc_start + (i64)seg_start;
    i64 row_hi = line_doc_start + (i64)seg_end;
    i64 ov_lo = i64_max(slo, row_lo);
    i64 ov_hi = i64_min(shi, row_hi);
    b32 past_eol = is_last_subrow && slo <= row_hi && shi > row_hi;
    if (ov_hi <= ov_lo && !past_eol) return 0;
    i32 bx0 = (ov_hi > ov_lo) ? (i32)(ov_lo - line_doc_start) : seg_end;
    i32 bx1 = (ov_hi > ov_lo) ? (i32)(ov_hi - line_doc_start) : seg_end;
    i32 sx0 = base_x + note_measure_span_px(lstr, seg_start, bx0, 0, font_st, fpx, eff_tab_w);
    i32 sx1 = base_x + note_measure_span_px(lstr, seg_start, bx1, 0, font_st, fpx, eff_tab_w);
    if (past_eol) sx1 += i32_max(NE_SEL_EOL_MIN_W, fpx / 2);
    draw_rect_fill(c, rect_make(sx0, row_y, i32_max(MD_HL_MIN_W, sx1 - sx0), lh), th->sel_bg);
    return 1;
}

static b32 md_wy_draw_code_sel_all(SwCanvas *c, const ThemePalette *th, const NoteTab *tab,
                                   const VisRowInfo *vr, Str lstr, b32 has_sel, i64 sel_lo, i64 sel_hi,
                                   i32 code_x, i32 body_y, i32 lh, i32 fpx, i32 eff_tab_w) {
    b32 hit = 0;
    if (has_sel && md_wy_draw_sel_span_style(c, th, lstr, vr->line_doc_start, vr->seg_start, vr->seg_end,
                                             vr->is_last_subrow, sel_lo, sel_hi,
                                             code_x, body_y, lh, OS_FONT_CODE, fpx, eff_tab_w)) {
        hit = 1;
    }
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (!ext || ext->mc.count <= 0 || ext->mc.mc_edit_gen != tab->doc.edit_gen) return hit;
    i32 cnt = i32_clamp(0, ext->mc.count, NOTE_MC_MAX_CURSORS);
    for (i32 k = 0; k < cnt; ++k) {
        NoteSubCursor sc = ext->mc.curs[k];
        if (!sc.has_sel || sc.cur == sc.anc) continue;
        if (md_wy_draw_sel_span_style(c, th, lstr, vr->line_doc_start, vr->seg_start, vr->seg_end,
                                      vr->is_last_subrow, i64_min(sc.cur, sc.anc), i64_max(sc.cur, sc.anc),
                                      code_x, body_y, lh, OS_FONT_CODE, fpx, eff_tab_w)) {
            hit = 1;
        }
    }
    return hit;
}

static i32 md_wy_draw_fence_row(NoteUi *ui, const NoteTab *tab, const VisRowInfo *vr, Str lstr, Rect text_r,
                                i32 text_pad_x, i32 lh, i32 fpx, f32 dpi, i32 eff_tab_w, b32 hot,
                                const SynSpan *spans, i32 span_count, Str find_q,
                                i64 sel_lo, i64 sel_hi, b32 has_sel) {
    if (vr->md_kind != MD_ROW_FENCE_BODY) {
        i32 end_x = md_draw_fence_row(ui, tab, vr, lstr, text_r, text_pad_x, lh, fpx, dpi, eff_tab_w,
                                      hot, spans, span_count, find_q, sel_lo, sel_hi, has_sel);
        if (has_sel && sel_lo <= vr->line_doc_start + (i64)lstr.len && sel_hi > vr->line_doc_start) {
            i32 card_w = 0;
            i32 card_x = md_fence_card_x(text_r, text_pad_x, &card_w);
            Color tint = rgba(ui->th->sel_bg.r, ui->th->sel_bg.g, ui->th->sel_bg.b, MD_WY_SEL_TINT_ALPHA);
            draw_rect_fill(ui->f.c, rect_make(card_x + 1, vr->y, i32_max(0, card_w - 2), vr->row_h), tint);
        }
        return end_x;
    }
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    i32 card_w = 0;
    i32 card_x = md_fence_card_x(text_r, text_pad_x, &card_w);
    Color card_bg = md_blend_color(th->bg, th->bar_bg, MD_BLEND_CARD_PCT);
    md_draw_card_strip(c, card_x, vr->y, card_w, vr->row_h, card_bg, th->bar_border, 0, 0);
    i32 code_x = card_x + ui_sc(dpi, (f32)MD_CODE_PAD_X, MD_CODE_PAD_MIN) - (app->word_wrap ? 0 : tab->scroll_x);
    i32 body_y = vr->y + vr->md_pad_top;
    Rect clip_r = rect_make(card_x + 1, vr->y, i32_max(0, card_w - 2), vr->row_h);
    canvas_push_clip(c, clip_r);
    b32 row_hl = editor_draw_row_overlay_bg_style(app, c, th, lstr, vr->line_idx, vr->seg_start, vr->seg_end,
                                                  body_y, lh, clip_r, code_x, OS_FONT_CODE, fpx, dpi, eff_tab_w);
    if (find_q.len > 0 && md_hl_find_on_styled_row(c, th, lstr, vr->seg_start, vr->seg_end, vr->line_doc_start,
                                                   find_q, app->find_case_sensitive, app->find_whole_word,
                                                   sel_lo, sel_hi, has_sel, code_x, body_y, lh, OS_FONT_CODE, fpx, eff_tab_w)) {
        row_hl = 1;
    }
    if (md_wy_draw_code_sel_all(c, th, tab, vr, lstr, has_sel, sel_lo, sel_hi,
                                code_x, body_y, lh, fpx, eff_tab_w)) {
        row_hl = 1;
    }
    const SynSpan *use_sp = (vr->syn_base_off >= 0) ? spans : 0;
    i32 use_n = (vr->syn_base_off >= 0) ? span_count : 0;
    i32 use_b = (vr->syn_base_off >= 0) ? vr->syn_base_off : 0;
    if (app->syntax_highlight && vr->md_level == 1u && vr->md_fence_lang != SYN_LANG_PLAIN && lstr.len > 0) {
        b32 cov = 0;
        for (i32 i = 0; use_sp && i < use_n && use_sp[i].start < use_b + (i32)lstr.len; ++i) {
            if (use_sp[i].end > use_b) cov = 1;
        }
        if (!cov) {
            SynSpan *ls = arena_push_raw(&app->frame, SynSpan, MD_LINE_SPAN_CAP);
            use_n = syn_tokenize(lstr, (SynLang)vr->md_fence_lang, ls, MD_LINE_SPAN_CAP);
            use_sp = ls;
            use_b = 0;
        }
    }
    i32 end_x = md_draw_code_text_row(c, th, lstr, vr->seg_start, vr->seg_end, code_x, body_y, lh, fpx, dpi, eff_tab_w,
                                      app->show_whitespace, use_sp, use_n, use_b, vr->is_last_subrow,
                                      tab->doc.eol, !row_hl, color_pack_xrgb(card_bg));
    canvas_pop_clip(c);
    return end_x;
}

static b32 md_wy_draw_inline_sel_one(SwCanvas *c, const ThemePalette *th, const VisRowInfo *vr, Str seg,
                                     i32 tx, i32 content_y, i32 hl_h, OS_FontStyle st, i32 use_px,
                                     f32 dpi, i32 tab_w, i64 slo, i64 shi, MdHlRect *hls, i32 *io_hl_n) {
    if (shi <= slo) return 0;
    i64 row_lo = vr->line_doc_start + (i64)vr->seg_start;
    i64 row_hi = vr->line_doc_start + (i64)vr->seg_end;
    i64 ov_lo = i64_max(slo, row_lo);
    i64 ov_hi = i64_min(shi, row_hi);
    b32 past_eol = vr->is_last_subrow && slo <= row_hi && shi > row_hi;
    if (ov_hi <= ov_lo && !past_eol) return 0;
    i32 sx0 = tx;
    i32 sx1 = tx;
    if (ov_hi > ov_lo) {
        md_hl_map_inline_span(th, seg, tx, content_y, hl_h, st, use_px, dpi, tab_w,
                              (isize)(ov_lo - row_lo), (isize)(ov_hi - row_lo), &sx0, &sx1);
    } else if (seg.len > 0) {
        sx0 = md_visual_caret_x(th, seg, tx, content_y, hl_h, st, use_px, dpi, tab_w, seg.len);
        sx1 = sx0;
    }
    if (past_eol) sx1 += i32_max(NE_SEL_EOL_MIN_W, use_px / 2);
    if (sx1 < sx0) sx1 = sx0;
    i32 sw = i32_max(MD_HL_MIN_W, sx1 - sx0);
    draw_rect_fill(c, rect_make(sx0, content_y, sw, hl_h), th->sel_bg);
    md_hl_push_rect(hls, io_hl_n, sx0, sx0 + sw, content_y, hl_h, th->sel_bg, rgba(0, 0, 0, 0), 0, 0);
    return 1;
}

static b32 md_wy_draw_inline_sel(SwCanvas *c, const ThemePalette *th, const NoteTab *tab, const VisRowInfo *vr,
                                 Str seg, i32 tx, i32 content_y, i32 hl_h, OS_FontStyle st, i32 use_px,
                                 f32 dpi, i32 tab_w, i64 sel_lo, i64 sel_hi, b32 has_sel,
                                 MdHlRect *hls, i32 *io_hl_n) {
    b32 hit = 0;
    if (has_sel && md_wy_draw_inline_sel_one(c, th, vr, seg, tx, content_y, hl_h, st, use_px, dpi, tab_w,
                                             sel_lo, sel_hi, hls, io_hl_n)) {
        hit = 1;
    }
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (!ext || ext->mc.count <= 0 || ext->mc.mc_edit_gen != tab->doc.edit_gen) return hit;
    i32 cnt = i32_clamp(0, ext->mc.count, NOTE_MC_MAX_CURSORS);
    for (i32 k = 0; k < cnt; ++k) {
        NoteSubCursor sc = ext->mc.curs[k];
        if (!sc.has_sel || sc.cur == sc.anc) continue;
        if (md_wy_draw_inline_sel_one(c, th, vr, seg, tx, content_y, hl_h, st, use_px, dpi, tab_w,
                                      i64_min(sc.cur, sc.anc), i64_max(sc.cur, sc.anc), hls, io_hl_n)) {
            hit = 1;
        }
    }
    return hit;
}

/* ---- Markdown Table List/Checkbox Prefix, Checkboxes & Rich Inline Cell Renderer ---- */

static Str md_tbl_strip_list_prefix(Str line, b32 *out_has_chk, b32 *out_chk, isize *out_mark_off) {
    if (out_has_chk) *out_has_chk = 0;
    if (out_chk) *out_chk = 0;
    if (out_mark_off) *out_mark_off = IDX_NONE;
    if (!line.data || line.len <= 2) return line;
    isize p = md_skip_ws(line, 0);
    if (p + 1 >= line.len) return line;
    u8 b = line.data[p];
    if ((b != '-' && b != '*' && b != '+') || (line.data[p + 1] != ' ' && line.data[p + 1] != '\t')) {
        return line;
    }
    isize q = md_skip_ws(line, p + 1);
    b32 has_chk = 0;
    b32 chk = 0;
    isize mark_off = IDX_NONE;
    if (q + MD_TASK_PREFIX_LEN < line.len &&
        line.data[q] == '[' && line.data[q + 2] == ']' &&
        (line.data[q + 1] == ' ' || line.data[q + 1] == 'x' || line.data[q + 1] == 'X') &&
        (line.data[q + MD_TASK_PREFIX_LEN] == ' ' || line.data[q + MD_TASK_PREFIX_LEN] == '\t')) {
        has_chk = 1;
        chk = (line.data[q + 1] != ' ') ? 1 : 0;
        mark_off = q + 1;
        q = md_skip_ws(line, q + MD_TASK_PREFIX_LEN);
    }
    if (q >= line.len || line.data[q] != '|') return line;
    if (out_has_chk) *out_has_chk = has_chk;
    if (out_chk) *out_chk = chk;
    if (out_mark_off) *out_mark_off = mark_off;
    return str_slice(line, q, line.len);
}

static inline i32 md_tbl_checkbox_size(i32 row_h, i32 fpx, f32 dpi) {
    i32 msz = ui_sc(dpi, (f32)MD_TASK_BOX_MIN, MD_TASK_BOX_MIN);
    i32 max_sz = (row_h > 0) ? i32_max(msz, row_h - MD_PAD_SM * 2) : i32_max(msz, fpx);
    return i32_clamp(msz, fpx - ui_sc(dpi, (f32)MD_PAD_XS, 1), max_sz);
}

static b32 md_tbl_block_has_row_chk(const NoteTab *tab, i64 start_ln, i64 end_ln) {
    if (!tab) return 0;
    MdTblLayoutCache *c = md_tbl_ensure_cache(tab);
    MdTblCacheSlot *slot = 0;
    if (c) {
        for (i32 i = 0; i < MD_TBL_CACHE_SLOTS; ++i) {
            MdTblCacheSlot *s = &c->slots[i];
            if (s->used && s->start_line == start_ln && s->end_line == end_ln) {
                if (s->has_chk_info) return s->has_row_chk;
                slot = s;
                break;
            }
        }
    }
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    b32 found = 0;
    for (i64 r = start_ln; lbuf && r <= end_ln && !found; ++r) {
        Str rs = str_make(lbuf, (isize)doc_read_line(&tab->doc, r, lbuf, NOTE_LINE_READ_CAP, 0, 0));
        b32 hc = 0;
        (void)md_tbl_strip_list_prefix(rs, &hc, 0, 0);
        if (hc) found = 1;
    }
    scratch_end(scratch);
    if (slot) {
        slot->has_chk_info = 1;
        slot->has_row_chk = found;
    }
    return found;
}

static i32 md_tbl_apply_row_chk_slot(const NoteTab *tab, i64 start_ln, i64 end_ln,
                                     i32 fpx, f32 dpi, i32 *io_card_x, i32 *io_card_w) {
    if (!md_tbl_block_has_row_chk(tab, start_ln, end_ln)) return 0;
    i32 sw = md_tbl_checkbox_size(0, fpx, dpi) + ui_sc(dpi, (f32)MD_LIST_GAP_X, MD_PAD_SM);
    *io_card_x += sw;
    *io_card_w = i32_max(1, *io_card_w - sw);
    return sw;
}

static void md_tbl_draw_checkbox_box(SwCanvas *c, const ThemePalette *th, const OS_Input *inp,
                                     Rect box_r, b32 chk, f32 dpi, b32 hot) {
    Rect hit_r = rect_make(box_r.x - MD_PAD_XS, box_r.y - MD_PAD_XS,
                           box_r.w + MD_PAD_XS * 2, box_r.h + MD_PAD_XS * 2);
    b32 bhot = hot && inp && ui_region_contains(hit_r, inp->mouse_x, inp->mouse_y);
    draw_rect_fill(c, box_r, chk ? th->accent_bg : (bhot ? th->hover_bg : th->input_bg));
    draw_rect_outline(c, box_r, (chk || bhot) ? th->accent_bg : th->input_border, 1);
    if (chk) {
        draw_icon_aa(c, rect_pad(box_r, ui_sc(dpi, (f32)MD_PAD_XS, MD_PAD_XS)), DRAW_ICON_CHECK, th->accent_fg);
    }
}

static void md_tbl_draw_row_checkbox(SwCanvas *c, const ThemePalette *th, const OS_Input *inp,
                                     Str lstr, i32 card_x, i32 row_y, i32 row_h,
                                     i32 fpx, f32 dpi, b32 hot) {
    b32 has_chk = 0;
    b32 chk = 0;
    (void)md_tbl_strip_list_prefix(lstr, &has_chk, &chk, 0);
    if (!has_chk) return;
    i32 sz = md_tbl_checkbox_size(row_h, fpx, dpi);
    Rect box_r = rect_make(card_x, row_y + (row_h - sz) / 2, sz, sz);
    md_tbl_draw_checkbox_box(c, th, inp, box_r, chk, dpi, hot);
}

static b32 md_tbl_try_toggle_row_checkbox(NoteUi *ui, NoteTab *tab, const VisRowInfo *vr, Str lstr,
                                          i32 card_x, i32 fpx, f32 dpi, b32 clicked) {
    if (!ui || !ui->app || !ui->f.inp || !tab || !vr || vr->md_kind != MD_ROW_TABLE_ROW) return 0;
    b32 has_chk = 0;
    b32 was_chk = 0;
    isize mark_off = IDX_NONE;
    (void)md_tbl_strip_list_prefix(lstr, &has_chk, &was_chk, &mark_off);
    if (!has_chk || mark_off < 0) return 0;
    i32 sz = md_tbl_checkbox_size(vr->row_h, fpx, dpi);
    Rect box_r = rect_make(card_x, vr->y + (vr->row_h - sz) / 2, sz, sz);
    Rect hit_r = rect_make(box_r.x - MD_PAD_XS, box_r.y - MD_PAD_XS,
                           box_r.w + MD_PAD_XS * 2, box_r.h + MD_PAD_XS * 2);
    if (!ui_region_contains(hit_r, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) return 0;
    if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
    if (!clicked) return 1;
    NoteMdTblEdit *ed = md_tbl_get_edit(tab);
    if (ed && ed->editing) (void)md_tbl_commit_edit(ui->app, tab, ui->now_sec);
    if (md_toggle_task_checkbox(tab, vr->line_doc_start + (i64)mark_off, was_chk, ui->now_sec)) {
        md_tbl_after_mut(ui->app, tab, md_tbl_get_edit(tab), 0, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
    return 1;
}

static b32 md_tbl_parse_checkbox(Str cell, b32 *out_checked, Str *out_rest, isize *out_mark_off) {
    if (!cell.data || cell.len < MD_TASK_PREFIX_LEN) return 0;
    isize p = md_skip_ws(cell, 0);
    if (p + 2 <= cell.len && cell.data[p] == '-' && (cell.data[p + 1] == ' ' || cell.data[p + 1] == '\t')) {
        p = md_skip_ws(cell, p + 1);
    }
    if (p + MD_TASK_PREFIX_LEN > cell.len || cell.data[p] != '[' || cell.data[p + 2] != ']') return 0;
    u8 ch = cell.data[p + 1];
    if (ch != ' ' && ch != 'x' && ch != 'X') return 0;
    isize after = p + MD_TASK_PREFIX_LEN;
    if (after < cell.len && cell.data[after] != ' ' && cell.data[after] != '\t') return 0;
    if (out_checked) *out_checked = (ch != ' ') ? 1 : 0;
    if (out_mark_off) *out_mark_off = p + 1;
    if (out_rest) *out_rest = md_tbl_trim_ws(str_slice(cell, after, cell.len));
    return 1;
}

static b32 md_tbl_has_rich_markup(Str s) {
    if (!s.data || s.len <= 0) return 0;
    for (isize i = 0; i < s.len; ++i) {
        u8 ch = s.data[i];
        if (ch == '`' || ch == '*' || ch == '_' || ch == '~' || ch == '\\' || ch == '[') return 1;
    }
    return 0;
}

static i32 md_tbl_emit_run(SwCanvas *c, OS_FontStyle st, i32 fpx, i32 x, i32 row_y, i32 row_h,
                           Str run, Color col, TextDeco deco) {
    if (run.len <= 0) return x;
    if (!c) return x + os_text_width(st, fpx, run);
    OS_FontMetrics fm = os_font_metrics(st, fpx);
    i32 ty = row_y + (row_h - fm.line_height) / 2;
    i32 pen_26_6 = x * (1 << OS_FONT_ADV_SHIFT);
    u32 prev_cp = 0u;
    (void)draw_text_pen_26_6(c, st, fpx, &pen_26_6, &prev_cp, ty, run, col, deco, 0, 0u);
    return (pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
}

static i32 md_tbl_inline_pass(SwCanvas *c, const ThemePalette *th, Str s, i32 start_x,
                              i32 row_y, i32 row_h, OS_FontStyle base_st, i32 fpx, f32 dpi,
                              Color base_col, TextDeco base_deco) {
    if (!s.data || s.len <= 0) return start_x;
    i32 x = start_x;
    isize pos = 0;
    i32 pill_px = i32_max(NE_FONT_PX_MIN, fpx - ui_sc(dpi, 1.0f, 1));
    OS_FontMetrics pfm = os_font_metrics(OS_FONT_CODE, pill_px);
    i32 ppx = ui_sc(dpi, (f32)MD_PAD_SM, MD_PAD_XS);
    i32 ppy = ui_sc(dpi, 1.0f, 1);
    Color pill_bg = th ? md_blend_color(th->bar_bg, th->hover_bg, MD_BLEND_PILL_PCT) : rgba(0, 0, 0, 0);
    Color code_col = md_inline_code_color(th);

    for (i32 step = 0; step < MD_WY_TBL_INLINE_MAX && pos < s.len; ++step) {
        isize prev_pos = pos;
        u8 ch = s.data[pos];
        if (ch == '\\' && pos + 1 < s.len && md_is_esc_punct(s.data[pos + 1])) {
            x = md_tbl_emit_run(c, base_st, fpx, x, row_y, row_h, str_slice(s, pos + 1, pos + 2), base_col, base_deco);
            pos += 2;
            continue;
        }
        if (ch == '`') {
            isize end_bt = IDX_NONE;
            for (isize k = pos + 1; k < s.len && end_bt == IDX_NONE; ++k) {
                if (s.data[k] == '`') end_bt = k;
            }
            if (end_bt != IDX_NONE && end_bt > pos + 1) {
                Str code = str_slice(s, pos + 1, end_bt);
                i32 cw = os_text_width(OS_FONT_CODE, pill_px, code);
                i32 pw = cw + ppx * 2;
                if (c && th) {
                    i32 ph = i32_min(i32_max(1, row_h - MD_PAD_XS), pfm.line_height + ppy * 2);
                    i32 py = row_y + (row_h - ph) / 2;
                    Rect pr = rect_make(x, py, pw, ph);
                    draw_rect_fill(c, pr, pill_bg);
                    draw_rect_outline(c, pr, th->bar_border, 1);
                    if (note_sheet_str_is_doc_formula(code)) {
                        i32 cy = py + (ph - pfm.line_height) / 2;
                        (void)note_sheet_draw_syn_text_deco(c, th, OS_FONT_CODE, pill_px, x + ppx, cy, code, code_col, base_deco);
                    } else {
                        (void)md_tbl_emit_run(c, OS_FONT_CODE, pill_px, x + ppx, py, ph, code, code_col, base_deco);
                    }
                }
                x += pw;
                pos = end_bt + 1;
                continue;
            }
        }
        if (ch == '[') {
            Str lbl = STR_EMPTY;
            Str url = STR_EMPTY;
            isize next_p = pos;
            if (md_try_parse_link(s, pos, &lbl, &url, &next_p)) {
                x = md_tbl_emit_run(c, base_st, fpx, x, row_y, row_h, lbl,
                                    th ? th->accent_bg : base_col, base_deco | DECO_UNDERLINE);
                pos = next_p;
                continue;
            }
        }
        if (ch == '~' && pos + 1 < s.len && s.data[pos + 1] == '~') {
            isize end_st = md_find_closing_delim(s, pos + 2, '~', 2, 0);
            if (end_st != IDX_NONE) {
                x = md_tbl_emit_run(c, base_st, fpx, x, row_y, row_h, str_slice(s, pos + 2, end_st),
                                    th ? th->muted_text : base_col, base_deco | DECO_STRIKETHROUGH);
                pos = end_st + 2;
                continue;
            }
        }
        if ((ch == '*' || ch == '_') && (ch != '_' || pos == 0 || !ascii_is_alnum(s.data[pos - 1]))) {
            i32 rd = 1;
            while (rd < MD_INLINE_DELIM_TRIPLE && pos + (isize)rd < s.len && s.data[pos + rd] == ch) rd++;
            if (pos + (isize)rd < s.len && s.data[pos + rd] != ' ') {
                isize ed = md_find_closing_delim(s, pos + (isize)rd, ch, rd, ch == '_');
                if (ed != IDX_NONE) {
                    OS_FontStyle st = (rd == MD_INLINE_DELIM_TRIPLE)
                                          ? OS_FONT_BOLD_ITALIC
                                          : ((rd == 2) ? OS_FONT_BOLD
                                                       : ((base_st == OS_FONT_BOLD) ? OS_FONT_BOLD_ITALIC : OS_FONT_ITALIC));
                    x = md_tbl_emit_run(c, st, fpx, x, row_y, row_h, str_slice(s, pos + (isize)rd, ed), base_col, base_deco);
                    pos = ed + (isize)rd;
                    continue;
                }
            }
        }
        isize r0 = pos++;
        while (pos < s.len && !md_is_esc_punct(s.data[pos])) pos++;
        x = md_tbl_emit_run(c, base_st, fpx, x, row_y, row_h, str_slice(s, r0, pos), base_col, base_deco);
        if (pos <= prev_pos) pos = prev_pos + 1;
    }
    return x;
}

static i32 md_tbl_measure_cell_rich(Str txt, OS_FontStyle base_st, i32 fpx, f32 dpi, b32 is_hdr) {
    if (!txt.data || txt.len <= 0) return 0;
    Str rest = STR_EMPTY;
    if (!is_hdr && md_tbl_parse_checkbox(txt, 0, &rest, 0)) {
        i32 box_sz = md_tbl_checkbox_size(0, fpx, dpi);
        i32 gap_x = ui_sc(dpi, (f32)MD_LIST_GAP_X, MD_PAD_SM);
        i32 rw = (rest.len > 0)
                     ? (md_tbl_has_rich_markup(rest)
                            ? md_tbl_inline_pass(0, 0, rest, 0, 0, fpx, base_st, fpx, dpi, rgba(0, 0, 0, 0), DECO_NONE)
                            : os_text_width(base_st, fpx, rest))
                     : 0;
        return box_sz + ((rest.len > 0) ? (gap_x + rw) : 0);
    }
    if (!md_tbl_has_rich_markup(txt)) return os_text_width(base_st, fpx, txt);
    return md_tbl_inline_pass(0, 0, txt, 0, 0, fpx, base_st, fpx, dpi, rgba(0, 0, 0, 0), DECO_NONE);
}

static b32 md_tbl_cell_checkbox_rect(Rect cr, Str txt, OS_FontStyle base_st, i32 fpx, f32 dpi,
                                     i32 pad_x, i32 rextra, MdTblAlign al,
                                     Rect *out_box, b32 *out_chk, Str *out_rest, i32 *out_text_x) {
    b32 chk = 0;
    Str rest = STR_EMPTY;
    if (!md_tbl_parse_checkbox(txt, &chk, &rest, 0)) return 0;
    i32 box_sz = md_tbl_checkbox_size(cr.h, fpx, dpi);
    i32 gap_x = ui_sc(dpi, (f32)MD_LIST_GAP_X, MD_PAD_SM);
    i32 rw = (rest.len > 0)
                 ? (md_tbl_has_rich_markup(rest)
                        ? md_tbl_inline_pass(0, 0, rest, 0, cr.y, cr.h, base_st, fpx, dpi, rgba(0, 0, 0, 0), DECO_NONE)
                        : os_text_width(base_st, fpx, rest))
                 : 0;
    i32 tot_w = box_sz + ((rest.len > 0) ? (gap_x + rw) : 0);
    i32 x0 = i32_max(cr.x + pad_x, md_tbl_aligned_x(cr, pad_x, rextra, tot_w, al));
    Rect br = rect_make(x0, cr.y + (cr.h - box_sz) / 2, box_sz, box_sz);
    if (out_box) *out_box = br;
    if (out_chk) *out_chk = chk;
    if (out_rest) *out_rest = rest;
    if (out_text_x) *out_text_x = br.x + br.w + gap_x;
    return 1;
}

static void md_tbl_draw_cell_rich(SwCanvas *c, const ThemePalette *th, Str txt, Str fit_plain,
                                  OS_FontStyle base_st, i32 fh, i32 fpx, f32 dpi,
                                  Rect cr, Rect clip_r, i32 pad_x, i32 rextra, i32 plain_tx,
                                  MdTblAlign al, b32 is_hdr, b32 hot, const OS_Input *inp) {
    if (!c || !th || txt.len <= 0 || clip_r.w <= 0 || clip_r.h <= 0) return;
    canvas_push_clip(c, clip_r);
    Rect box_r = {0};
    b32 chk = 0;
    Str rest = STR_EMPTY;
    i32 rtx = cr.x + pad_x;
    if (!is_hdr && md_tbl_cell_checkbox_rect(cr, txt, base_st, fpx, dpi, pad_x, rextra, al,
                                             &box_r, &chk, &rest, &rtx)) {
        md_tbl_draw_checkbox_box(c, th, inp, box_r, chk, dpi, hot);
        if (rest.len > 0) {
            Color fg = chk ? th->muted_text : th->text;
            TextDeco deco = chk ? DECO_STRIKETHROUGH : DECO_NONE;
            (void)md_tbl_inline_pass(c, th, rest, rtx, cr.y, cr.h, base_st, fpx, dpi, fg, deco);
        }
        canvas_pop_clip(c);
        return;
    }
    if (!md_tbl_has_rich_markup(txt)) {
        if (fit_plain.len > 0) draw_text(c, base_st, fpx, plain_tx, cr.y + (cr.h - fh) / 2, fit_plain, th->text);
        canvas_pop_clip(c);
        return;
    }
    i32 rich_w = md_tbl_inline_pass(0, th, txt, 0, cr.y, cr.h, base_st, fpx, dpi, th->text, DECO_NONE);
    i32 avail_w = i32_max(0, cr.w - pad_x * 2 - rextra);
    i32 tx = (rich_w <= avail_w) ? md_tbl_aligned_x(cr, pad_x, rextra, rich_w, al) : (cr.x + pad_x);
    (void)md_tbl_inline_pass(c, th, txt, tx, cr.y, cr.h, base_st, fpx, dpi, th->text, DECO_NONE);
    canvas_pop_clip(c);
}

static b32 md_tbl_try_toggle_checkbox(NoteUi *ui, NoteTab *tab, const VisRowInfo *vr, Str lstr,
                                      i32 col, i32 ncols, Rect cr, MdTblAlign al,
                                      i32 pad_x, i32 fpx, f32 dpi, b32 clicked) {
    if (!ui || !ui->app || !ui->f.inp || !tab || !vr || vr->md_kind != MD_ROW_TABLE_ROW) return 0;
    if (col < 0 || col >= ncols || col >= MD_TBL_MAX_COLS) return 0;
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    MdTblCellSpan *spans = arena_push_raw(&app->frame, MdTblCellSpan, MD_TBL_MAX_COLS);
    i32 nc = md_tbl_parse_pipe_row_spans(lstr, spans, ncols);
    if (col >= nc) return 0;
    isize mark_off = 0;
    b32 was_chk = 0;
    if (!md_tbl_parse_checkbox(spans[col].raw, &was_chk, 0, &mark_off)) return 0;
    Str txt = md_tbl_unescape_clean(&app->frame, spans[col].raw);
    Rect box_r = {0};
    if (!md_tbl_cell_checkbox_rect(cr, txt, OS_FONT_REGULAR, fpx, dpi, pad_x, 0, al, &box_r, 0, 0, 0)) return 0;
    Rect hit_r = rect_make(box_r.x - MD_PAD_XS, box_r.y - MD_PAD_XS,
                           box_r.w + MD_PAD_XS * 2, box_r.h + MD_PAD_XS * 2);
    if (!ui_region_contains(hit_r, inp->mouse_x, inp->mouse_y)) return 0;
    if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
    if (!clicked) return 1;
    i64 check_off = vr->line_doc_start + (i64)spans[col].raw_s + (i64)mark_off;
    if (md_toggle_task_checkbox(tab, check_off, was_chk, ui->now_sec)) {
        md_tbl_after_mut(app, tab, md_tbl_get_edit(tab), 0, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
    return 1;
}

static i32 md_wrap_prose_segs(Str line, i32 marker_len, OS_FontStyle st, i32 use_px,
                              i32 eff_tab_w, i32 max_w, NoteWrapSeg *segs, i32 max_segs) {
    Str body = str_slice(line, marker_len, line.len);
    if (body.len <= 0 || max_segs <= 0) {
        if (max_segs > 0) {
            segs[0].start = marker_len;
            segs[0].end = (i32)line.len;
            segs[0].width_px = 0;
            return 1;
        }
        return 0;
    }
    if (str_find(body, STR("](")) < 0) {
        i32 nseg = note_wrap_line(body, st, use_px, eff_tab_w, max_w, segs, max_segs);
        for (i32 i = 0; i < nseg; ++i) {
            segs[i].start += marker_len;
            segs[i].end += marker_len;
        }
        return nseg;
    }
    i32 nseg = 0;
    isize seg_start = 0;
    i32 seg_w = 0;
    isize pos = 0;
    for (i32 step = 0; step < MD_INLINE_MAX_STEPS && pos < body.len; ++step) {
        isize tok_s = pos;
        isize tok_e = pos;
        i32 tok_w = 0;
        if (body.data[pos] == '\\' && pos + 1 < body.len && md_is_esc_punct(body.data[pos + 1])) {
            tok_e = pos + 2;
            tok_w = os_text_width(st, use_px, str_slice(body, pos + 1, pos + 2));
        } else if (body.data[pos] == '[') {
            Str lbl = STR_EMPTY;
            Str url = STR_EMPTY;
            isize next = 0;
            if (md_try_parse_link(body, pos, &lbl, &url, &next) && next > pos) {
                tok_e = next;
                tok_w = os_text_width(st, use_px, lbl);
            } else {
                tok_e = pos + 1;
                tok_w = os_text_width(st, use_px, str_slice(body, pos, pos + 1));
            }
        } else if (body.data[pos] == ' ' || body.data[pos] == '\t') {
            while (tok_e < body.len && (body.data[tok_e] == ' ' || body.data[tok_e] == '\t')) tok_e++;
            tok_w = note_measure_span_px(body, tok_s, tok_e, seg_w, st, use_px, eff_tab_w);
        } else {
            while (tok_e < body.len && body.data[tok_e] != ' ' && body.data[tok_e] != '\t' &&
                   body.data[tok_e] != '\\' && body.data[tok_e] != '[') {
                tok_e++;
                if (body.data[tok_e - 1] == ']') break;
            }
            if (tok_e <= tok_s) tok_e = tok_s + 1;
            tok_w = os_text_width(st, use_px, str_slice(body, tok_s, tok_e));
        }
        if (seg_w > 0 && seg_w + tok_w > max_w && tok_s > seg_start && nseg + 1 < max_segs) {
            segs[nseg].start = marker_len + (i32)seg_start;
            segs[nseg].end = marker_len + (i32)tok_s;
            segs[nseg].width_px = seg_w;
            nseg++;
            seg_start = tok_s;
            seg_w = 0;
        }
        seg_w += tok_w;
        pos = tok_e;
    }
    if (nseg < max_segs) {
        segs[nseg].start = marker_len + (i32)seg_start;
        segs[nseg].end = (i32)line.len;
        segs[nseg].width_px = seg_w;
        nseg++;
    }
    return nseg;
}

static void md_copy_fenced_block(const NoteDoc *doc, i64 open_line) {
    if (!doc || open_line < 0 || open_line >= doc_total_lines(doc)) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    Str ol = str_make(lbuf, (isize)doc_read_line(doc, open_line, lbuf, NOTE_LINE_READ_CAP, 0, 0));
    char fch = '`';
    i32 flen = MD_FENCE_MIN_LEN;
    (void)md_parse_fence_line(ol, 0, 0, 0, &fch, &flen, 0);
    u8 *out = arena_push_raw(scratch.arena, u8, MD_COPY_BUF_CAP);
    os_clipboard_set(str_make(out, md_read_fence_body(doc, open_line, fch, flen, out, MD_COPY_BUF_CAP, MD_COPY_MAX_LINES, lbuf)));
    scratch_end(scratch);
}

static u8 md_para_align_before(const NoteDoc *doc, i64 line_idx) {
    if (!doc || line_idx <= 0) return 0u;
    NoteTab *tab = (NoteTab *)doc;
    MdFenceCache *fc = (MdFenceCache *)tab->md_fence_cache;
    if (fc) {
        md_fence_cache_sync(fc, doc);
        if (fc->align_line == line_idx) return fc->align_val;
    }
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    u8 res = 0u;
    if (fc && fc->align_line == line_idx - 1) {
        Str ps = str_make(lbuf, (isize)doc_read_line(doc, line_idx - 1, lbuf, NOTE_LINE_READ_CAP, 0, 0));
        b32 pb = 0;
        u8 al = md_parse_directive(ps, &pb);
        res = (al != 0u) ? ((al == MD_ALIGN_LEFT) ? 0u : al) : ((pb || str_trim(ps).len == 0) ? 0u : fc->align_val);
    } else {
        for (i32 k = 1; k <= MD_ALIGN_SCAN_MAX && line_idx - (i64)k >= 0; ++k) {
            Str ps = str_make(lbuf, (isize)doc_read_line(doc, line_idx - (i64)k, lbuf, NOTE_LINE_READ_CAP, 0, 0));
            b32 pb = 0;
            u8 al = md_parse_directive(ps, &pb);
            if (al != 0u) {
                res = (al == MD_ALIGN_LEFT) ? 0u : al;
                break;
            }
            if (pb || str_trim(ps).len == 0) break;
        }
    }
    scratch_end(scratch);
    if (fc) {
        fc->align_line = line_idx;
        fc->align_val = res;
    }
    return res;
}
