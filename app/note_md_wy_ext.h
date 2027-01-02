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
    MD_WY_TBL_INLINE_MAX = 512,
};

static const f32 MD_WORD_LTR_W_IN      = 8.50f;
static const f32 MD_WORD_A4_W_IN       = 8.27f;
static const f32 MD_WORD_MARGIN_MIN_IN = 0.25f;
static const f32 MD_WORD_MARGIN_MAX_IN = 2.50f;
static const f32 MD_WORD_MARGIN_DEF_IN = 1.00f;
static const f32 MD_WORD_MIN_BODY_IN   = 1.00f;
static const f32 MD_WORD_MIN_PPI       = 28.0f;

static i32 md_word_first_indent_px(const NoteApp *app, const NoteTab *tab, i32 avail_w) {
    if (!tab || !tab->word_mode || tab->word_first_indent_in <= 0.0f || avail_w <= 0) return 0;
    f32 base_ppi = editor_physical_ppi(app);
    f32 ppi = base_ppi;
    if (tab->word_page_layout && !tab->is_diff && !tab->doc.is_binary) {
        f32 pw_in = tab->word_paper_a4 ? MD_WORD_A4_W_IN : MD_WORD_LTR_W_IN;
        f32 ml_in = f32_clamp(MD_WORD_MARGIN_MIN_IN,
                              tab->word_margin_l_in > 0.0f ? tab->word_margin_l_in : MD_WORD_MARGIN_DEF_IN,
                              MD_WORD_MARGIN_MAX_IN);
        f32 mr_in = f32_clamp(MD_WORD_MARGIN_MIN_IN,
                              tab->word_margin_r_in > 0.0f ? tab->word_margin_r_in : MD_WORD_MARGIN_DEF_IN,
                              MD_WORD_MARGIN_MAX_IN);
        f32 body_in = f32_max(MD_WORD_MIN_BODY_IN, pw_in - ml_in - mr_in);
        i32 pad_x = editor_text_pad_x(app);
        i32 gut_w = editor_gutter_width(app, tab);
        f32 est_ppi = (f32)(avail_w + pad_x * 2 + gut_w) / body_in;
        ppi = f32_clamp(MD_WORD_MIN_PPI, est_ppi, base_ppi);
    }
    i32 fi = (i32)(tab->word_first_indent_in * ppi + MD_HL_ROUND_HALF);
    return i32_clamp(0, fi, i32_max(0, avail_w / MD_WORD_FI_DIV));
}

static i32 md_hl_span_width_px(Str seg, isize s0, isize s1, i32 pen_rel_26_6,
                               OS_FontStyle st, i32 px, i32 tab_w, i32 jsp) {
    i32 hw_26_6 = note_measure_span_26_6(seg, s0, s1, pen_rel_26_6, st, px, tab_w);
    if (jsp > 0) {
        for (isize k = s0; k < s1; ++k) {
            if (seg.data[k] == ' ') hw_26_6 += jsp;
        }
    }
    i32 x0 = (pen_rel_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
    i32 x1 = (pen_rel_26_6 + hw_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
    return i32_max(0, x1 - x0);
}

static i32 md_row_just_sp_26_6(const VisRowInfo *vr, Str seg, i32 avail_w, OS_FontStyle st,
                               i32 use_px, f32 dpi, i32 tab_w) {
    if (!vr || vr->md_kind != MD_ROW_PARAGRAPH || vr->md_level != MD_ALIGN_JUST || vr->is_last_subrow) return 0;
    if (!seg.data || seg.len <= 0 || avail_w <= 0) return 0;
    isize len = seg.len;
    while (len > 0 && seg.data[len - 1] == ' ') len--;
    i32 sp = 0;
    for (isize i = 0; i < len; ++i) {
        if (seg.data[i] == '\\' && i + 1 < len && md_is_esc_punct(seg.data[i + 1])) {
            i++;
            continue;
        }
        if (seg.data[i] == '`') {
            isize end_bt = IDX_NONE;
            for (isize k = i + 1; k < seg.len && end_bt == IDX_NONE; ++k) {
                if (seg.data[k] == '`') end_bt = k;
            }
            if (end_bt != IDX_NONE && end_bt > i + 1) {
                i = end_bt;
                continue;
            }
        }
        if (seg.data[i] == ' ') sp++;
    }
    if (sp <= 0) return 0;
    i32 rw = md_draw_inline_runs(0, 0, str_slice(seg, 0, len), 0, 0, 0, use_px, st, use_px,
                                 dpi, tab_w, rgba(0, 0, 0, 0), DECO_NONE, 0, 0u, 0, 0);
    i32 gap = avail_w - rw;
    if (gap <= 0 || gap * 2 > avail_w) return 0;
    return (gap << OS_FONT_ADV_SHIFT) / sp;
}

static b32 md_toggle_task_checkbox(NoteTab *tab, i64 check_off, b32 is_checked, f64 now_sec) {
    if (!tab || check_off < 0 || check_off >= tab->doc.total_bytes) return 0;
    i64 sc = tab->doc.cursor;
    i64 sa = tab->doc.sel_anchor;
    b32 ss = tab->doc.has_sel;
    tab->doc.sel_anchor = check_off;
    tab->doc.cursor = check_off + 1;
    tab->doc.has_sel = 1;
    b32 ok = doc_insert_text(&tab->doc, is_checked ? STR(" ") : STR("x"), now_sec, 0);
    tab->doc.cursor = sc;
    tab->doc.sel_anchor = sa;
    tab->doc.has_sel = ss;
    if (ok && tab->is_scratch && tab->scratch_dirty_since == 0.0) tab->scratch_dirty_since = now_sec;
    return ok;
}

static i64 md_hit_doc_offset(const VisRowInfo *vr, Str lstr, i32 mouse_x, const EditorHitCtx *hc) {
    if (vr->md_kind == MD_ROW_FENCE_BODY) {
        i32 card_x = md_fence_card_x(hc->text_r, hc->text_pad_x, 0);
        i32 code_x = card_x + ui_sc(hc->dpi, (f32)MD_CODE_PAD_X, MD_CODE_PAD_MIN) - hc->hscroll;
        isize b = note_byte_from_x_px(lstr, vr->seg_start, vr->seg_end,
                                      mouse_x - code_x, OS_FONT_CODE, hc->fpx, hc->eff_tab_w);
        return vr->line_doc_start + (i64)b;
    }
    if (vr->md_kind == MD_ROW_RAW || vr->md_kind == MD_ROW_HR || vr->md_kind == MD_ROW_PAGE_BREAK ||
        vr->md_kind == MD_ROW_DIRECTIVE || vr->md_kind == MD_ROW_IMAGE ||
        vr->md_kind == MD_ROW_FENCE_OPEN || vr->md_kind == MD_ROW_FENCE_CLOSE ||
        vr->md_kind == MD_ROW_TABLE_HDR || vr->md_kind == MD_ROW_TABLE_SEP || vr->md_kind == MD_ROW_TABLE_ROW) {
        isize b = note_byte_from_x_px(lstr, vr->seg_start, vr->seg_end,
                                      mouse_x - hc->base_x, OS_FONT_MONO, hc->fpx, hc->eff_tab_w);
        return vr->line_doc_start + (i64)b;
    }
    i32 tx = hc->base_x;
    i32 use_px = hc->fpx;
    OS_FontStyle st = OS_FONT_REGULAR;
    md_row_inline_layout(vr, lstr, hc->text_r, hc->base_x, hc->text_pad_x, hc->hscroll, hc->fpx, hc->dpi, hc->eff_tab_w, &tx, &st, &use_px);
    if (mouse_x <= tx) return vr->line_doc_start + (i64)vr->seg_start;
    Str seg = str_slice(lstr, vr->seg_start, vr->seg_end);
    i32 jsp = md_row_just_sp_26_6(vr, seg, i32_max(1, hc->text_r.w - hc->text_pad_x * 2 - (tx - hc->base_x)), st, use_px, hc->dpi, hc->eff_tab_w);
    MdLinkHit q = { .want_offset = 1, .target_x_26_6 = mouse_x * (1 << OS_FONT_ADV_SHIFT), .just_sp_26_6 = jsp };
    (void)md_draw_inline_runs(0, 0, seg,
                              tx, vr->y, vr->y, vr->row_h, st, use_px, hc->dpi, hc->eff_tab_w,
                              rgba(0, 0, 0, 0), DECO_NONE, 0, 0u, 0, &q);
    return vr->line_doc_start + (i64)vr->seg_start + (i64)q.hit_byte;
}

static Color md_inline_code_color(const ThemePalette *th) {
    b32 is_dark = (!th || ((i32)th->bg.r + (i32)th->bg.g + (i32)th->bg.b) < MD_LUMA_LIGHT) ? 1 : 0;
    return is_dark ? rgba(MD_WY_CODE_DK_R, MD_WY_CODE_DK_G, MD_WY_CODE_DK_B, RGBA_MAX)
                   : rgba(MD_WY_CODE_LT_R, MD_WY_CODE_LT_G, MD_WY_CODE_LT_B, RGBA_MAX);
}

/* ---- Exact WYSIWYG Caret Measurement, Rendering & Vertical Nav ---- */

static i32 md_visual_caret_x_ex(const ThemePalette *th, Str seg, i32 tx, i32 row_y, i32 row_h,
                                OS_FontStyle st, i32 use_px, f32 dpi, i32 tab_w, isize byte_off, i32 jsp) {
    if (!seg.data || seg.len <= 0 || byte_off <= 0) return tx;
    isize clamped = isize_clamp(0, byte_off, seg.len);
    MdLinkHit q;
    mem_zero(&q, sizeof(q));
    q.span_q.active = 1;
    q.span_q.q_lo = clamped;
    q.span_q.q_hi = seg.len + 1;
    q.just_sp_26_6 = jsp;
    i32 end_x = md_draw_inline_runs(0, th, seg, tx, row_y, row_y, row_h, st, use_px, dpi, tab_w,
                                    rgba(0, 0, 0, 0), DECO_NONE, 0, 0u, 0, &q);
    return q.span_q.has_lo ? q.span_q.x0 : end_x;
}

static i32 md_visual_caret_x(const ThemePalette *th, Str seg, i32 tx, i32 row_y, i32 row_h,
                             OS_FontStyle st, i32 use_px, f32 dpi, i32 tab_w, isize byte_off) {
    return md_visual_caret_x_ex(th, seg, tx, row_y, row_h, st, use_px, dpi, tab_w, byte_off, 0);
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
        i32 code_x = card_x + ui_sc(dpi, (f32)MD_CODE_PAD_X, MD_CODE_PAD_MIN) - (note_tab_effective_word_wrap(app, tab) ? 0 : tab->scroll_x);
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
    md_row_inline_layout(vr, lstr, text_r, base_x, text_pad_x, note_tab_effective_word_wrap(app, tab) ? 0 : tab->scroll_x,
                         fpx, dpi, eff_tab_w, &tx, &st, &use_px);
    Str seg = str_slice(lstr, vr->seg_start, vr->seg_end);
    isize seg_off = (rel_cur > (i64)vr->seg_start)
                        ? isize_min((isize)(rel_cur - (i64)vr->seg_start), seg.len)
                        : 0;
    i32 jsp = md_row_just_sp_26_6(vr, seg, i32_max(1, text_r.w - text_pad_x * 2 - (tx - base_x)), st, use_px, dpi, eff_tab_w);
    i32 cx = md_visual_caret_x_ex(th, seg, tx, content_y, hl_h, st, use_px, dpi, eff_tab_w, seg_off, jsp);
    Color bg_c = (vr->md_kind == MD_ROW_QUOTE) ? md_blend_color(th->bg, th->bar_bg, MD_BLEND_QUOTE_PCT) : th->bg;
    note_ime_draw_and_spot(app, c, th, inp, st, use_px, cx, content_y, hl_h, text_r, caret_w, bg_c);
}

static i32 md_nav_x_for_byte(const MdLineInfo *inf, Str lstr, i32 seg_start, i32 seg_end,
                             i32 rel_cur, OS_FontStyle raw_style, i32 fpx, f32 dpi, i32 eff_tw) {
    i32 clamped = i32_clamp(seg_start, rel_cur, seg_end);
    if (!inf || inf->kind == MD_ROW_RAW) {
        return note_measure_span_px(lstr, seg_start, clamped, 0, raw_style, fpx, eff_tw);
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
    return note_measure_span_px(lstr, seg_start, clamped, 0, raw_style, fpx, eff_tw);
}

static isize md_nav_byte_for_x(const MdLineInfo *inf, Str lstr, i32 seg_start, i32 seg_end,
                               i32 x_px, OS_FontStyle raw_style, i32 fpx, f32 dpi, i32 eff_tw) {
    if (!inf || inf->kind == MD_ROW_RAW) {
        return note_byte_from_x_px(lstr, seg_start, seg_end, x_px, raw_style, fpx, eff_tw);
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
    return note_byte_from_x_px(lstr, seg_start, seg_end, x_px, raw_style, fpx, eff_tw);
}

/* ---- WYSIWYG Selection Highlights (Inline Prose) ---- */

static b32 md_wy_draw_inline_sel_one(SwCanvas *c, const ThemePalette *th, const VisRowInfo *vr, Str seg,
                                     i32 tx, i32 content_y, i32 hl_h, OS_FontStyle st, i32 use_px,
                                     f32 dpi, i32 tab_w, i32 jsp, i64 slo, i64 shi, MdHlRect *hls, i32 *io_hl_n) {
    i64 ov_lo = 0;
    i64 ov_hi = 0;
    b32 past_eol = 0;
    if (!md_wy_clip_sel_row(vr->line_doc_start, vr->seg_start, vr->seg_end, vr->is_last_subrow,
                            slo, shi, &ov_lo, &ov_hi, &past_eol)) {
        return 0;
    }
    i64 row_lo = vr->line_doc_start + (i64)vr->seg_start;
    i32 sx0 = tx;
    i32 sx1 = tx;
    if (ov_hi > ov_lo) {
        md_hl_map_inline_span(th, seg, tx, content_y, hl_h, st, use_px, dpi, tab_w, jsp,
                              (isize)(ov_lo - row_lo), (isize)(ov_hi - row_lo), &sx0, &sx1);
    } else if (seg.len > 0) {
        sx0 = md_visual_caret_x_ex(th, seg, tx, content_y, hl_h, st, use_px, dpi, tab_w, seg.len, jsp);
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
                                 f32 dpi, i32 tab_w, i32 jsp, i64 sel_lo, i64 sel_hi, b32 has_sel,
                                 MdHlRect *hls, i32 *io_hl_n) {
    b32 hit = 0;
    if (has_sel && md_wy_draw_inline_sel_one(c, th, vr, seg, tx, content_y, hl_h, st, use_px, dpi, tab_w, jsp,
                                             sel_lo, sel_hi, hls, io_hl_n)) {
        hit = 1;
    }
    const NoteTabV3Ext *ext = note_tab_v3_get(tab);
    if (!ext || ext->mc.count <= 0 || ext->mc.mc_edit_gen != tab->doc.edit_gen) return hit;
    i32 cnt = i32_clamp(0, ext->mc.count, NOTE_MC_MAX_CURSORS);
    for (i32 k = 0; k < cnt; ++k) {
        NoteSubCursor sc = ext->mc.curs[k];
        if (!sc.has_sel || sc.cur == sc.anc) continue;
        if (md_wy_draw_inline_sel_one(c, th, vr, seg, tx, content_y, hl_h, st, use_px, dpi, tab_w, jsp,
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
        if (ch == '*' || ch == '_') {
            isize i0 = 0;
            isize i1 = 0;
            isize next_p = pos;
            OS_FontStyle st = base_st;
            if (md_parse_emph_delim(s, pos, base_st, &i0, &i1, &next_p, &st)) {
                x = md_tbl_emit_run(c, st, fpx, x, row_y, row_h, str_slice(s, i0, i1), base_col, base_deco);
                pos = next_p;
                continue;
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

static void md_wrap_break_token_cp(Str body, isize tok_s, isize tok_e, i32 marker_len,
                                   OS_FontStyle st, i32 use_px, i32 eff_tab_w, i32 max_w,
                                   NoteWrapSeg *segs, i32 max_segs, i32 *io_nseg,
                                   isize *io_seg_start, i32 *io_seg_w) {
    isize p = tok_s;
    while (p < tok_e) {
        i32 clen = 1;
        if (body.data[p] >= UTF8_ASCII_LIMIT) {
            i32 ul = editor_utf8_strict_len(body.data + p, body.data + tok_e, 0);
            if (ul > 0) clen = ul;
        }
        i32 cw = note_measure_span_px(body, p, p + clen, *io_seg_w, st, use_px, eff_tab_w);
        if (*io_seg_w > 0 && *io_seg_w + cw > max_w && p > *io_seg_start && *io_nseg + 1 < max_segs) {
            segs[*io_nseg].start = marker_len + (i32)*io_seg_start;
            segs[*io_nseg].end = marker_len + (i32)p;
            segs[*io_nseg].width_px = *io_seg_w;
            (*io_nseg)++;
            *io_seg_start = p;
            *io_seg_w = 0;
            cw = note_measure_span_px(body, p, p + clen, 0, st, use_px, eff_tab_w);
        }
        *io_seg_w += cw;
        p += clen;
    }
}

static i32 md_wrap_prose_segs(Str line, i32 marker_len, i32 first_ind, OS_FontStyle st, i32 use_px,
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
    if (first_ind <= 0 && str_find(body, STR("](")) < 0) {
        i32 nseg = note_wrap_line(body, st, use_px, eff_tab_w, max_w, segs, max_segs);
        for (i32 i = 0; i < nseg; ++i) {
            segs[i].start += marker_len;
            segs[i].end += marker_len;
        }
        return nseg;
    }
    i32 nseg = 0;
    isize seg_start = 0;
    i32 seg_w = (first_ind > 0) ? first_ind : 0;
    isize pos = 0;
    for (i32 step = 0; step < MD_INLINE_MAX_STEPS && pos < body.len; ++step) {
        isize tok_s = pos;
        isize tok_e = pos;
        i32 tok_w = 0;
        b32 is_ws = 0;
        b32 is_plain = 0;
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
            is_ws = 1;
            while (tok_e < body.len && (body.data[tok_e] == ' ' || body.data[tok_e] == '\t')) tok_e++;
            tok_w = note_measure_span_px(body, tok_s, tok_e, seg_w, st, use_px, eff_tab_w);
        } else {
            is_plain = 1;
            while (tok_e < body.len && body.data[tok_e] != ' ' && body.data[tok_e] != '\t' &&
                   body.data[tok_e] != '\\' && body.data[tok_e] != '[') {
                tok_e++;
                if (body.data[tok_e - 1] == ']') break;
            }
            if (tok_e <= tok_s) tok_e = tok_s + 1;
            tok_w = os_text_width(st, use_px, str_slice(body, tok_s, tok_e));
        }
        if (is_ws) {
            seg_w += tok_w;
            if (seg_w >= max_w && tok_e < body.len && nseg + 1 < max_segs) {
                segs[nseg].start = marker_len + (i32)seg_start;
                segs[nseg].end = marker_len + (i32)tok_e;
                segs[nseg].width_px = seg_w;
                nseg++;
                seg_start = tok_e;
                seg_w = 0;
            }
        } else if (seg_w + tok_w > max_w) {
            u32 first_cp = 0u;
            b32 first_cjk = (is_plain && body.data[tok_s] >= UTF8_ASCII_LIMIT &&
                             editor_utf8_strict_len(body.data + tok_s, body.data + tok_e, &first_cp) > 0 &&
                             note_cp_is_cjk(first_cp)) ? 1 : 0;
            if (!first_cjk && seg_w > 0 && tok_s > seg_start && nseg + 1 < max_segs) {
                segs[nseg].start = marker_len + (i32)seg_start;
                segs[nseg].end = marker_len + (i32)tok_s;
                segs[nseg].width_px = seg_w;
                nseg++;
                seg_start = tok_s;
                seg_w = 0;
            }
            if (is_plain && seg_w + tok_w > max_w && nseg + 1 < max_segs) {
                md_wrap_break_token_cp(body, tok_s, tok_e, marker_len, st, use_px, eff_tab_w, max_w,
                                       segs, max_segs, &nseg, &seg_start, &seg_w);
            } else {
                seg_w += tok_w;
            }
        } else {
            seg_w += tok_w;
        }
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
