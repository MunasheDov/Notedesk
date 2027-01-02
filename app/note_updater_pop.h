#pragma once

/*
 * app/note_updater_pop.h — NoteDesk Updater Popover with Multi-Version Changelog (Pure C11).
 * Included by app/note_popovers.c. Zero libc, zero OS headers.
 */

#include "app/note_updater_guard.h"
#include "app/note_instances.h"
#include "app/note_updater_sel.h"

enum {
    UPOP_W_MIN          = 300,
    UPOP_BOX_H_MIN      = 110,
    UPOP_BOX_EMPTY_MIN  = 38,
    UPOP_BOX_PAD_MIN    = 5,
    UPOP_BULLET_IND_MIN = 10,
    UPOP_LINE_GAP_MIN   = 2,
    UPOP_SEC_GAP_MIN    = 6,
    UPOP_BADGE_PAD_MIN  = 4,
    UPOP_SBAR_MIN_W     = 8,
    UPOP_SRC_ROW_MIN    = 16,
    UPOP_CHK_ROW_MIN    = 16,
    UPOP_GAP_MIN        = 4,
    UPOP_WRAP_SEG_CAP   = 64,
    UPOP_BTN_PAD_X      = 16,
    UPOP_CHECK_MIN_W    = 80,
    UPOP_HDR_TITLE_MIN  = 140,
};

static const f32 UPOP_W_DP          = 440.0f;
static const f32 UPOP_BOX_H_DP      = 210.0f;
static const f32 UPOP_BOX_EMPTY_DP  = 44.0f;
static const f32 UPOP_BOX_PAD_DP    = 8.0f;
static const f32 UPOP_BULLET_IND_DP = 12.0f;
static const f32 UPOP_LINE_GAP_DP   = 3.0f;
static const f32 UPOP_SEC_GAP_DP    = 8.0f;
static const f32 UPOP_BADGE_PAD_DP  = 5.0f;
static const f32 UPOP_SBAR_W_DP     = 10.0f;
static const f32 UPOP_SRC_ROW_DP    = 18.0f;
static const f32 UPOP_CHK_ROW_DP    = 20.0f;
static const f32 UPOP_GAP_DP        = 6.0f;
static const f32 UPOP_WHEEL_STEP    = 84.0f;

static b32 note_updater_source_visible(const NoteApp *app) {
    if (!app) return 0;
    if (app->updater_source_open || app->focus == FOCUS_UPDATER_URL ||
        app->focus == FOCUS_UPDATER_FALLBACK) {
        return 1;
    }
    if (app->updater.stage == UPD_STAGE_ERROR) return 1;
    if (app->update_url[0] && !str_eq_nocase(str_from_cstr(app->update_url),
                                             str_from_cstr(NOTE_DEFAULT_UPDATE_URL))) {
        return 1;
    }
    if (app->update_fallback_url[0]) return 1;
    return 0;
}

typedef struct {
    i32 pad_x;
    i32 pad_y;
    i32 spd_s;
    i32 btn_h;
    i32 gap;
    i32 src_h;
    i32 chk_h;
} NoteUpdLayout;

static NoteUpdLayout note_updater_layout(f32 z) {
    NoteUpdLayout l;
    l.pad_x = ui_sc(z, POP_SET_PAD_X_DP, POP_SET_PAD_X_MIN);
    l.pad_y = ui_sc(z, POP_SET_PAD_Y_DP, POP_SET_PAD_Y_MIN);
    l.spd_s = ui_sc(z, POP_SET_SPD_DP, POP_SET_SPD_MIN);
    l.btn_h = ui_sc(z, POP_SET_BTN_H_DP, POP_SET_BTN_MIN_H);
    l.gap   = ui_sc(z, UPOP_GAP_DP, UPOP_GAP_MIN);
    l.src_h = ui_sc(z, UPOP_SRC_ROW_DP, UPOP_SRC_ROW_MIN);
    l.chk_h = ui_sc(z, UPOP_CHK_ROW_DP, UPOP_CHK_ROW_MIN);
    return l;
}

static Rect note_updater_calc_rect(const NoteApp *app, const ChromeAnchors *ca,
                                   i32 win_w, i32 win_h, f32 z) {
    NoteUpdLayout l = note_updater_layout(z);
    i32 hdr_h    = note_pop_hdr_height(z);
    b32 has_cl   = (app->updater.changelog[0] != 0 || note_bundled_changelog().len > 0);
    i32 box_h    = has_cl ? ui_sc(z, UPOP_BOX_H_DP, UPOP_BOX_H_MIN)
                          : ui_sc(z, UPOP_BOX_EMPTY_DP, UPOP_BOX_EMPTY_MIN);
    b32 show_src = note_updater_source_visible(app);

    i32 src_extra = show_src ? ((l.gap + l.btn_h) * 2) : 0;
    i32 total_h = 2 + hdr_h + 1 + l.pad_y + l.spd_s + l.gap + box_h + l.gap + l.chk_h + l.gap + l.src_h +
                  src_extra + l.gap + l.btn_h + l.pad_y;
    i32 pw = i32_min(ui_sc(z, UPOP_W_DP, UPOP_W_MIN), i32_max(UPOP_W_MIN, win_w - POP_EDGE_PAD));
    i32 ph = i32_min(total_h, i32_max(POP_MIN_CLAMP_H, win_h - ca->status_h - POP_EDGE_PAD));
    return note_pop_anchor_above(ca->updater_btn, pw, ph, win_w, win_h, ca->status_h);
}

typedef struct {
    b32            has_sel;
    isize          sel_lo;
    isize          sel_hi;
    NoteUpdVisRow *rows;
    i32            row_count;
    i32            row_cap;
} NoteUpdClCtx;

static void note_updater_draw_row_sel(SwCanvas *c, const ThemePalette *th, const NoteUpdClCtx *ctx,
                                      OS_FontStyle style, i32 f12, i32 lh, i32 row_x, i32 dy,
                                      Str text, isize flat_start, isize flat_end,
                                      const NupMdSpan *spans, i32 span_count, isize seg_in_body) {
    if (!ctx || !ctx->has_sel || text.len <= 0) return;
    isize ov_lo = (ctx->sel_lo > flat_start) ? ctx->sel_lo : flat_start;
    isize ov_hi = (ctx->sel_hi < flat_end) ? ctx->sel_hi : flat_end;
    if (ov_hi <= ov_lo) return;
    i32 x0 = row_x + nup_styled_text_x(text, seg_in_body, spans, span_count, style, f12, ov_lo - flat_start);
    i32 x1 = row_x + nup_styled_text_x(text, seg_in_body, spans, span_count, style, f12, ov_hi - flat_start);
    if (ctx->sel_hi > flat_end) x1 += NPOP_SEL_CONT_PAD;
    if (x1 > x0) draw_rect_fill(c, rect_make(x0, dy, x1 - x0, lh), th->sel_bg);
}

static void note_updater_push_row(NoteUpdClCtx *ctx, i32 y, i32 h, i32 x, OS_FontStyle style,
                                  Str text, isize flat_start, isize flat_end,
                                  isize logical_lo, isize logical_hi,
                                  const NupMdSpan *spans, i32 span_count, isize seg_in_body) {
    if (!ctx || !ctx->rows || ctx->row_count >= ctx->row_cap) return;
    NoteUpdVisRow *r = &ctx->rows[ctx->row_count++];
    r->y = y;
    r->h = h;
    r->x = x;
    r->style = style;
    r->text = text;
    r->flat_start = flat_start;
    r->flat_end = flat_end;
    r->logical_lo = logical_lo;
    r->logical_hi = logical_hi;
    r->spans = spans;
    r->span_count = span_count;
    r->seg_in_body = seg_in_body;
}

/* Measures or renders markdown changelog lines inside inner_r, returning total content height. */
static i32 note_updater_changelog_layout(Arena *a, SwCanvas *c, const ThemePalette *th, Str changelog,
                                         const char *cur_ver, i32 f12, i32 f11, f32 z,
                                         Rect inner_r, i32 scroll_px, b32 draw,
                                         NoteWrapSeg *segs, i32 seg_cap, NoteUpdClCtx *ctx) {
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_BOLD, f11);
    i32 line_step = fm12.line_height + ui_sc(z, UPOP_LINE_GAP_DP, UPOP_LINE_GAP_MIN);
    i32 sec_gap   = ui_sc(z, UPOP_SEC_GAP_DP, UPOP_SEC_GAP_MIN);
    i32 bul_ind   = ui_sc(z, UPOP_BULLET_IND_DP, UPOP_BULLET_IND_MIN);
    i32 badge_pad = ui_sc(z, UPOP_BADGE_PAD_DP, UPOP_BADGE_PAD_MIN);

    i32 y = 0;
    i32 cur_tier = 1;
    b32 saw_newer = 0;
    b32 drew_prev_div = 0;
    b32 first_sec = 1;
    isize flat_pos = 0;

    Str rem = changelog;
    while (rem.len > 0) {
        Cut ln = str_cut(rem, '\n');
        rem = ln.ok ? ln.tail : STR_EMPTY;
        Str raw = ln.head;
        if (raw.len > 0 && raw.data[raw.len - 1] == '\r') raw.len--;
        Str line = str_trim(raw);
        if (line.len == 0) continue;
        if (line.len >= 2 && line.data[0] == '#' && line.data[1] == ' ') continue;

        char ver_buf[UPD_VER_CAP] = {0};
        Str hdr_lbl = STR_EMPTY;
        if (upd_changelog_parse_header(line, ver_buf, &hdr_lbl)) {
            if (flat_pos > 0) flat_pos += 2;
            isize hdr_lo = flat_pos;
            flat_pos += hdr_lbl.len;
            isize hdr_hi = flat_pos;

            i32 cmp = upd_semver_cmp(ver_buf, cur_ver);
            cur_tier = (cmp > 0) ? 1 : ((cmp == 0) ? 0 : -1);
            if (cur_tier > 0) saw_newer = 1;

            if (!first_sec) {
                y += sec_gap;
                if (saw_newer && cur_tier <= 0 && !drew_prev_div) {
                    drew_prev_div = 1;
                    i32 dy = inner_r.y + y - scroll_px;
                    if (draw && dy >= inner_r.y - 2 && dy <= inner_r.y + inner_r.h + 2) {
                        draw_rect_fill(c, rect_make(inner_r.x, dy, inner_r.w, 1), th->bar_border);
                    }
                    y += sec_gap;
                }
            }
            first_sec = 0;

            if (ctx && ctx->rows) {
                note_updater_push_row(ctx, y, line_step, inner_r.x, OS_FONT_BOLD, hdr_lbl,
                                      hdr_lo, hdr_hi, hdr_lo, hdr_hi, 0, 0, 0);
            }
            i32 dy = inner_r.y + y - scroll_px;
            if (draw && dy + line_step > inner_r.y && dy < inner_r.y + inner_r.h) {
                note_updater_draw_row_sel(c, th, ctx, OS_FONT_BOLD, f12, fm12.line_height,
                                          inner_r.x, dy, hdr_lbl, hdr_lo, hdr_hi, 0, 0, 0);
                Color hcol = (cur_tier > 0) ? th->success_fg
                                            : ((cur_tier == 0) ? th->text : th->muted_text);
                i32 hw = draw_text(c, OS_FONT_BOLD, f12, inner_r.x, dy, hdr_lbl, hcol);
                if (cur_tier > 0) {
                    Str tag = STR("NEW");
                    i32 tw = os_text_width(OS_FONT_BOLD, f11, tag) + badge_pad * 2;
                    i32 th_b = fm11.line_height + 2;
                    i32 bx = inner_r.x + hw + badge_pad;
                    i32 by = dy + (fm12.line_height - th_b) / 2;
                    if (bx + tw <= inner_r.x + inner_r.w) {
                        draw_rect_fill(c, rect_make(bx, by, tw, th_b), th->accent_bg);
                        draw_text(c, OS_FONT_BOLD, f11, bx + badge_pad, by + 1, tag, th->accent_fg);
                    }
                }
            }
            y += line_step;
            continue;
        }

        b32 is_subhdr = (line.len >= NUP_SUBHDR_PFX_LEN && line.data[0] == '#' && line.data[1] == '#' &&
                         line.data[2] == '#' && line.data[NUP_SUBHDR_PFX_LEN - 1] == ' ');
        b32 is_bullet = (!is_subhdr && line.len >= 2 && (line.data[0] == '-' || line.data[0] == '*') && line.data[1] == ' ');
        Str raw_body = is_subhdr ? str_trim(str_slice(line, NUP_SUBHDR_PFX_LEN, line.len))
                                 : (is_bullet ? str_trim(str_slice(line, 2, line.len)) : line);
        NupMdSpan *line_spans = (a && (draw || (ctx && ctx->rows)))
                                    ? arena_push_raw(a, NupMdSpan, NUP_MAX_LINE_SPANS)
                                    : 0;
        i32 span_n = 0;
        Str body = a ? nup_parse_md_inline(a, raw_body, line_spans, line_spans ? NUP_MAX_LINE_SPANS : 0, &span_n)
                     : raw_body;
        if (flat_pos > 0) flat_pos += 1;
        if (is_bullet) flat_pos += 2;
        isize body_base = flat_pos;
        flat_pos += body.len;
        isize body_end = flat_pos;

        OS_FontStyle body_style = is_subhdr ? OS_FONT_BOLD : OS_FONT_REGULAR;
        i32 tx = inner_r.x + (is_bullet ? bul_ind : 0);
        i32 wrap_w = i32_max(UPOP_BOX_EMPTY_MIN, inner_r.w - (is_bullet ? bul_ind : 0));
        Color bcol = (cur_tier >= 0) ? th->text : th->muted_text;

        isize pos = 0;
        b32 first_line = 1;
        while (pos < body.len) {
            Str slice = str_slice(body, pos, body.len);
            i32 nseg = note_wrap_line(slice, body_style, f12, NOTE_TAB_WIDTH_DEF,
                                      wrap_w, segs, seg_cap);
            if (nseg <= 0) break;
            for (i32 si = 0; si < nseg; ++si) {
                Str raw_seg = str_slice(slice, segs[si].start, segs[si].end);
                Str seg = str_trim(raw_seg);
                isize seg_lo = (seg.len > 0) ? (isize)(seg.data - body.data) : (pos + segs[si].start);
                isize seg_hi = seg_lo + seg.len;
                isize r_lo = body_base + seg_lo;
                isize r_hi = body_base + seg_hi;
                if (ctx && ctx->rows) {
                    note_updater_push_row(ctx, y, line_step, tx, body_style, seg,
                                          r_lo, r_hi, body_base, body_end, line_spans, span_n, seg_lo);
                }
                i32 dy = inner_r.y + y - scroll_px;
                if (draw && dy + line_step > inner_r.y && dy < inner_r.y + inner_r.h) {
                    if (is_bullet && first_line) {
                        draw_text(c, OS_FONT_BOLD, f12, inner_r.x + 1, dy, STR("•"), th->muted_text);
                    }
                    if (seg.len > 0) {
                        isize sel_rel_lo = 0;
                        isize sel_rel_hi = 0;
                        if (ctx && ctx->has_sel) {
                            isize ov_lo = (ctx->sel_lo > r_lo) ? ctx->sel_lo : r_lo;
                            isize ov_hi = (ctx->sel_hi < r_hi) ? ctx->sel_hi : r_hi;
                            if (ov_hi > ov_lo) {
                                sel_rel_lo = ov_lo - r_lo;
                                sel_rel_hi = ov_hi - r_lo;
                            }
                        }
                        note_updater_draw_row_sel(c, th, ctx, body_style, f12, fm12.line_height,
                                                  tx, dy, seg, r_lo, r_hi, line_spans, span_n, seg_lo);
                        nup_draw_styled_seg(c, th, seg, seg_lo, line_spans, span_n,
                                            body_style, f12, fm12.line_height, tx, dy, bcol,
                                            sel_rel_lo, sel_rel_hi);
                    }
                }
                y += line_step;
                first_line = 0;
            }
            isize adv = segs[nseg - 1].end;
            if (adv <= 0) break;
            pos += adv;
        }
    }
    return y;
}

/* Measures changelog content height inside box_r, shrinking inner if scrollbar is needed. */
static i32 note_changelog_measure_box(NoteApp *app, const ThemePalette *th, Str cl,
                                      Rect box_r, i32 f12, i32 f11, f32 z, NoteWrapSeg *segs,
                                      Rect *out_inner, b32 *out_need_sb) {
    Arena *a = app ? &app->frame : 0;
    i32 box_pad = ui_sc(z, UPOP_BOX_PAD_DP, UPOP_BOX_PAD_MIN);
    i32 sbar_w  = ui_sc(z, UPOP_SBAR_W_DP, UPOP_SBAR_MIN_W);
    Rect inner = rect_pad(box_r, box_pad);
    if (inner.w < UPOP_BOX_EMPTY_MIN) inner.w = UPOP_BOX_EMPTY_MIN;
    if (inner.h < 1) inner.h = 1;
    i32 ch = note_updater_changelog_layout(a, 0, th, cl, NOTE_VERSION_STR, f12, f11, z,
                                           inner, 0, 0, segs, UPOP_WRAP_SEG_CAP, 0);
    b32 need_sb = (ch > inner.h) ? 1 : 0;
    if (need_sb) {
        (void)rect_cut_right(&inner, sbar_w + 2);
        if (inner.w < UPOP_BOX_EMPTY_MIN) inner.w = UPOP_BOX_EMPTY_MIN;
        ch = note_updater_changelog_layout(a, 0, th, cl, NOTE_VERSION_STR, f12, f11, z,
                                           inner, 0, 0, segs, UPOP_WRAP_SEG_CAP, 0);
    }
    if (out_inner) *out_inner = inner;
    if (out_need_sb) *out_need_sb = need_sb;
    return ch;
}

static void note_draw_changelog_fallback_sel(NoteUi *ui, UiFrame *puf, Rect box_r, Str fb,
                                             i32 f12, f32 z) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    i32 box_pad = ui_sc(z, UPOP_BOX_PAD_DP, UPOP_BOX_PAD_MIN);
    Rect inner = rect_pad(box_r, box_pad);
    if (inner.w < 1) inner.w = 1;
    if (inner.h < 1) inner.h = 1;

    u64 hash = hash64_str(fb);
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (v3) nup_sel_validate(v3, NPOP_SEL_CHANGELOG, hash, fb.len);

    b32 hot = note_editor_canvas_begin(c, inp, puf->allow_input, box_r);
    if (hot && puf->cursor) *puf->cursor = OS_CURSOR_IBEAM;
    if (hot && inp->btn_pressed[OS_MBTN_LEFT] && v3) {
        isize hit = textbox_pos_from_x_style(fb, inp->mouse_x - inner.x, OS_FONT_REGULAR, f12);
        b32 shift = (inp->mods & OS_MOD_SHIFT) != 0u;
        nup_sel_begin_press(app, v3, NPOP_SEL_CHANGELOG, hash, fb, hit, 0, fb.len,
                            inp->mouse_x, inp->mouse_y, shift, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
    if (v3 && v3->pop_sel_target == NPOP_SEL_CHANGELOG && v3->pop_sel_dragging) {
        if (!inp->btn_down[OS_MBTN_LEFT]) v3->pop_sel_dragging = 0;
        else {
            isize dpos = textbox_pos_from_x_style(fb, inp->mouse_x - inner.x, OS_FONT_REGULAR, f12);
            if (nup_sel_update_drag(v3, fb, dpos, 0, fb.len)) *ui->f.needs_redraw = 1;
        }
    }

    NoteUpdClCtx ctx = {0};
    ctx.has_sel = nup_sel_range(v3, NPOP_SEL_CHANGELOG, hash, fb.len, &ctx.sel_lo, &ctx.sel_hi);
    OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, f12);
    canvas_push_clip(c, inner);
    note_updater_draw_row_sel(c, th, &ctx, OS_FONT_REGULAR, f12, fm.line_height,
                              inner.x, inner.y, fb, 0, fb.len, 0, 0, 0);
    draw_text(c, OS_FONT_REGULAR, f12, inner.x, inner.y, fb, th->muted_text);
    canvas_pop_clip(c);
    note_editor_canvas_end(c);
}

/* Shared scrollable changelog box used by both Updater popover and Changelog modal. */
static void note_draw_changelog_box(NoteUi *ui, UiFrame *puf, Rect box_r, Str cl,
                                    Str empty_fallback, ScrollState *sc,
                                    i32 f12, i32 f11, f32 z) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    if (box_r.h < UPOP_BOX_EMPTY_MIN) box_r.h = UPOP_BOX_EMPTY_MIN;
    draw_rect_fill(c, box_r, th->input_bg);
    draw_rect_outline(c, box_r, th->bar_border, 1);

    if (cl.len > 0) {
        NoteWrapSeg *segs = arena_push_raw(&app->frame, NoteWrapSeg, UPOP_WRAP_SEG_CAP);
        Rect inner = {0};
        b32 need_sb = 0;
        i32 content_h = note_changelog_measure_box(app, th, cl, box_r, f12, f11, z,
                                                   segs, &inner, &need_sb);
        note_pop_step_scroll_ex(ui, box_r, (f32)content_h, (f32)inner.h,
                                UPOP_WHEEL_STEP, puf->allow_input, sc);

        i32 sbar_w = ui_sc(z, UPOP_SBAR_W_DP, UPOP_SBAR_MIN_W);
        Rect hit_r = box_r;
        if (need_sb) (void)rect_cut_right(&hit_r, sbar_w + 2);
        if (hit_r.w < 1) hit_r.w = 1;

        NoteAppV3State *v3 = note_app_v3_ensure(app);
        b32 hot = note_editor_canvas_begin(c, inp, puf->allow_input && !sc->dragging_bar, hit_r);
        if (hot && puf->cursor) *puf->cursor = OS_CURSOR_IBEAM;

        b32 want_press = (hot && inp->btn_pressed[OS_MBTN_LEFT]);
        b32 want_drag = (v3 && v3->pop_sel_target == NPOP_SEL_CHANGELOG && v3->pop_sel_dragging);
        if (want_drag && !inp->btn_down[OS_MBTN_LEFT]) {
            v3->pop_sel_dragging = 0;
            want_drag = 0;
        }
        b32 has_active = (v3 && v3->pop_sel_target == NPOP_SEL_CHANGELOG);
        NoteUpdClCtx ctx = {0};
        if (want_press || want_drag || has_active) {
            Str flat = note_updater_changelog_flat(&app->frame, cl, STR_EMPTY);
            u64 hash = hash64_str(flat);
            if (v3) nup_sel_validate(v3, NPOP_SEL_CHANGELOG, hash, flat.len);
            if (want_drag && need_sb) {
                f32 max_s = f32_max(0.0f, (f32)(content_h - inner.h));
                if (inp->mouse_y < inner.y && sc->cur_y > 0.0f) {
                    i32 st = i32_clamp(NPOP_SEL_DRAG_MIN_S, (inner.y - inp->mouse_y) / NPOP_SEL_DRAG_DIV, NPOP_SEL_DRAG_MAX_S);
                    sc->target_y = f32_clamp(0.0f, sc->cur_y - (f32)st, max_s);
                    sc->cur_y = sc->target_y;
                    *ui->f.needs_redraw = 1;
                } else if (inp->mouse_y > inner.y + inner.h && sc->cur_y < max_s) {
                    i32 st = i32_clamp(NPOP_SEL_DRAG_MIN_S, (inp->mouse_y - (inner.y + inner.h)) / NPOP_SEL_DRAG_DIV, NPOP_SEL_DRAG_MAX_S);
                    sc->target_y = f32_clamp(0.0f, sc->cur_y + (f32)st, max_s);
                    sc->cur_y = sc->target_y;
                    *ui->f.needs_redraw = 1;
                }
            }
            i32 sc_px_hit = (i32)(sc->cur_y + 0.5f);
            if ((want_press || want_drag) && v3 && flat.len > 0) {
                NoteUpdVisRow *rows = arena_push_raw(&app->frame, NoteUpdVisRow, NPOP_SEL_ROWS_CAP);
                NoteUpdClCtx col_ctx = { .rows = rows, .row_cap = rows ? NPOP_SEL_ROWS_CAP : 0 };
                (void)note_updater_changelog_layout(&app->frame, 0, th, cl, NOTE_VERSION_STR, f12, f11, z,
                                                    inner, sc_px_hit, 0, segs, UPOP_WRAP_SEG_CAP, &col_ctx);
                isize llo = 0, lhi = flat.len;
                isize hit = nup_hit_rows(col_ctx.rows, col_ctx.row_count, flat.len, inner, sc_px_hit,
                                         inp->mouse_x, inp->mouse_y, f12, &llo, &lhi);
                if (want_press) {
                    b32 shift = (inp->mods & OS_MOD_SHIFT) != 0u;
                    nup_sel_begin_press(app, v3, NPOP_SEL_CHANGELOG, hash, flat, hit, llo, lhi,
                                        inp->mouse_x, inp->mouse_y, shift, ui->now_sec);
                    *ui->f.needs_redraw = 1;
                } else if (nup_sel_update_drag(v3, flat, hit, llo, lhi)) {
                    *ui->f.needs_redraw = 1;
                }
            }
            ctx.has_sel = nup_sel_range(v3, NPOP_SEL_CHANGELOG, hash, flat.len, &ctx.sel_lo, &ctx.sel_hi);
        }

        i32 sc_px = (i32)(sc->cur_y + 0.5f);
        canvas_push_clip(c, inner);
        (void)note_updater_changelog_layout(&app->frame, c, th, cl, NOTE_VERSION_STR, f12, f11, z,
                                            inner, sc_px, 1, segs, UPOP_WRAP_SEG_CAP,
                                            ctx.has_sel ? &ctx : 0);
        canvas_pop_clip(c);
        note_editor_canvas_end(c);
        if (need_sb) {
            Rect sbr = rect_get_right(rect_pad(box_r, 1), sbar_w);
            ui_scrollbar(puf, sbr, (f32)content_h, (f32)inner.h, sc);
        }
    } else if (empty_fallback.len > 0) {
        note_draw_changelog_fallback_sel(ui, puf, box_r, empty_fallback, f12, z);
    }
}

static void note_pop_draw_url_row(NoteUi *ui, UiFrame *puf, ChromeAnchors *ca, Rect r,
                                  TextBox *tb, Str placeholder, NoteFocusKind focus_kind) {
    if (ui_textbox(puf, r, tb, placeholder, ui->app->focus == focus_kind)) {
        ca->textbox_clicked = 1;
        note_updater_sel_clear(ui->app);
        ui->app->focus = focus_kind;
        *ui->f.needs_redraw = 1;
    }
}

static void note_draw_updater_popover(NoteUi *ui, UiFrame *puf, ChromeAnchors *ca, Rect pop_rect) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    NotePopFonts pf = note_pop_fonts_calc(app, z);
    NoteUpdLayout l = note_updater_layout(z);

    Rect client = {0};
    Rect hdr_r = {0};
    if (!note_pop_clipped_hdr_begin(ui, puf, pop_rect, z, &hdr_r, &client)) return;
    Str copy_lbl = (app->updater.stage == UPD_STAGE_ERROR && !note_updater_has_selection(app))
                       ? STR("Copy Error")
                       : STR("Copy");
    if (note_pop_hdr_btn(puf, th, &hdr_r, copy_lbl, pf.f11, 1, UPOP_HDR_TITLE_MIN)) {
        (void)note_updater_copy_text(app, 1);
        *ui->f.needs_redraw = 1;
    }
    Str title = str_fmt(&app->frame, "NoteDesk Updates \xE2\x80\x94 v%s", NOTE_VERSION_STR);
    note_pop_hdr_title(app, c, th, hdr_r, z, pf.f13, title);
    Rect body = rect_pad_xy(client, l.pad_x, l.pad_y);

    Color st_col = th->muted_text;
    b32 st_bold = 0;
    Str st_txt = note_updater_status_text(app, &app->frame, th, &st_col, &st_bold);
    Rect st_r = rect_cut_top(&body, l.spd_s);
    note_updater_draw_status_selectable(ui, puf, st_r, st_txt, st_col, st_bold, pf.f12);
    (void)rect_cut_top(&body, l.gap);

    b32 show_src = note_updater_source_visible(app);
    Rect act_row = rect_cut_bottom(&body, l.btn_h);
    (void)rect_cut_bottom(&body, l.gap);
    Rect fb_r = {0};
    Rect url_r = {0};
    if (show_src) {
        fb_r = rect_cut_bottom(&body, l.btn_h);
        (void)rect_cut_bottom(&body, l.gap);
        url_r = rect_cut_bottom(&body, l.btn_h);
        (void)rect_cut_bottom(&body, l.gap);
    }
    Rect src_toggle_r = rect_cut_bottom(&body, l.src_h);
    (void)rect_cut_bottom(&body, l.gap);
    Rect chk_r = rect_cut_bottom(&body, l.chk_h);
    (void)rect_cut_bottom(&body, l.gap);

    Str cl = str_from_cstr(app->updater.changelog);
    if (cl.len <= 0) cl = note_bundled_changelog();
    Str fallback = (app->updater.stage == UPD_STAGE_CHECKING)
                       ? STR("Checking for release notes…")
                       : (app->updater.notes[0] ? str_from_cstr(app->updater.notes)
                                                : STR("No changelog available."));
    note_draw_changelog_box(ui, puf, body, cl, fallback, &app->updater_pop_scroll, pf.f12, pf.f11, z);

    if (ui_checkbox(puf, chk_r, STR("Auto-check for updates"), pf.f12, app->update_auto_check)) {
        app->update_auto_check = !app->update_auto_check;
        note_app_mark_config_dirty(app, 1, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }

    Str src_lbl = show_src ? STR("▾ Update source") : STR("▸ Update source");
    if (ui_link_text(puf, src_toggle_r.x, src_toggle_r.y + (src_toggle_r.h - pf.fm12.line_height) / 2,
                     pf.f12, src_lbl, th->muted_text, th->text, 0, 0)) {
        app->updater_source_open = !app->updater_source_open;
        if (!app->updater_source_open &&
            (app->focus == FOCUS_UPDATER_URL || app->focus == FOCUS_UPDATER_FALLBACK)) {
            app->focus = FOCUS_EDITOR;
        }
        *ui->f.needs_redraw = 1;
    }

    if (show_src) {
        note_pop_draw_url_row(ui, puf, ca, url_r, &app->updater_url_box,
                              STR("Primary manifest URL…"), FOCUS_UPDATER_URL);
        note_pop_draw_url_row(ui, puf, ca, fb_r, &app->updater_fallback_box,
                              STR("Fallback manifest URL (optional)…"), FOCUS_UPDATER_FALLBACK);
    }

    b32 busy = (app->updater.stage == UPD_STAGE_CHECKING ||
                app->updater.stage == UPD_STAGE_DOWNLOADING);
    i32 check_w = i32_max(ui_sc(z, POP_UPD_BTN_W_DP, UPOP_CHECK_MIN_W),
                          os_text_width(OS_FONT_REGULAR, pf.f12, STR("Check Now")) + UPOP_BTN_PAD_X);
    Rect check_r = rect_cut_left(&act_row, check_w);
    (void)rect_cut_left(&act_row, l.gap);

    if (ui_button(puf, check_r, STR("Check Now"), pf.f12, !busy, 0, 0, 0).clicked) {
        app->updater.stage = UPD_STAGE_CHECKING;
        app->updater.error[0] = 0;
        note_jobs_start_update_check(app);
        *ui->f.needs_redraw = 1;
    }
    if (app->updater.stage == UPD_STAGE_AVAILABLE && act_row.w > 0) {
        Str dl_lbl = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf.f12, STR("Download"),
                                        act_row.w - POP_ROW_PAD_MIN * 2);
        if (ui_button(puf, act_row, dl_lbl, pf.f12, 1, 0, 1, 0).clicked) {
            note_jobs_start_update_download(app);
            *ui->f.needs_redraw = 1;
        }
    } else if (app->updater.stage == UPD_STAGE_READY_RESTART && act_row.w > 0) {
        Str rs_lbl = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, pf.f12, STR("Restart & Update"),
                                        act_row.w - POP_ROW_PAD_MIN * 2);
        if (ui_button(puf, act_row, rs_lbl, pf.f12, 1, 0, 1, 0).clicked) {
            OS_WindowPlacement cur_wp = {0};
            if (os_window_get_placement(&cur_wp)) app->saved_win = cur_wp;
            note_jobs_wait_undo_save();
            note_app_flush_scratches_and_undo(app, ui->now_sec, 1);
            note_jobs_flush_io();
            note_app_save_config(app);
            for (i32 ti = 0; app->tabs && ti < app->tab_count; ++ti) {
                note_tab_free_vis_preview(&app->tabs[ti]);
            }
            (void)note_instances_prepare_update_restart(app, 0, 0, 0);
            note_instances_unregister(app);
            b32 was_primary = !app->is_secondary_instance;
            note_upd_arm_backup_ex(app->cache_dir, app->updater.available_version,
                                   NOTE_VERSION_STR, was_primary);
            os_window_hide();
            if (app->agent_ipc_active) {
                os_window_set_extra_wait_fd_ex(IDX_NONE, 0);
                os_window_set_extra_wait_handle(0);
                os_ipc_close(&app->agent_ipc);
                app->agent_ipc_active = 0;
            }
            os_instance_release(&app->instance_lock);
            if (!os_self_replace_and_restart(app->updater.staged_path)) {
                os_window_show();
                note_upd_clear_pending(app->cache_dir);
                if (app->cache_dir[0]) {
                    ArenaTemp lscr = scratch_begin(0, 0);
                    char *lpath = arena_push(lscr.arena, char, PATH_CAP);
                    isize ln = cstr_fmt(lpath, PATH_CAP, "%s/instance.lock", app->cache_dir);
                    if (ln > 0 && ln < PATH_CAP) (void)os_instance_acquire(lpath, &app->instance_lock);
                    scratch_end(lscr);
                }
                note_instances_register(app, 0);
                app->updater.stage = UPD_STAGE_ERROR;
                cstr_copy_cstr(app->updater.error, (isize)sizeof(app->updater.error),
                               "Could not replace executable (check permissions or close other instances)");
                *ui->f.needs_redraw = 1;
            }
        }
    }
    canvas_pop_clip(c);
}
