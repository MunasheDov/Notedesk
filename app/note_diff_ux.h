#pragma once
/* app/note_diff_ux.h — In-Diff Search, Row Selection, Copy & Keyboard Hunk Apply (Pure C11).
 * Included by app/note_diff_view.h. Zero libc/POSIX, Win64 -Wstack-usage=4096 safe. */

enum {
    NDIFF_UX_SLOTS        = 4,
    NDIFF_FIND_H_MIN      = 24,
    NDIFF_FIND_TB_MIN_W   = 110,
    NDIFF_FIND_TB_MAX_W   = 260,
    NDIFF_FIND_PAD_MIN    = 6,
    NDIFF_FIND_GAP_MIN    = 4,
    NDIFF_FIND_BADGE_CAP  = 48,
    NDIFF_SEL_ALPHA       = 44,
    NDIFF_SEL_BAR_W       = 2,
    NDIFF_COPY_INIT_CAP   = 4096,
    NDIFF_COPY_MAX_BYTES  = 4 * 1024 * 1024,
    NDIFF_MATCH_MAX_LINE  = 64,
};

static const f32 NDIFF_FIND_H_DP    = 28.0f;
static const f32 NDIFF_FIND_TB_W_DP = 210.0f;
static const f32 NDIFF_FIND_PAD_DP  = 8.0f;
static const f32 NDIFF_FIND_GAP_DP  = 6.0f;
static const u64 NDIFF_UX_HASH_MIX  = 0x9E3779B97F4A7C15ull;

typedef struct {
    const NoteDiffView *dv;
    u64     use_seq;
    b32     find_open;
    b32     find_focused;
    TextBox find_box;
    u64     find_hash;
    i32     match_count;
    i32     cur_match_idx;
    i32     cur_match_vrow;
    i32     cur_match_side;
    b32     has_sel;
    i32     sel_anchor;
    i32     sel_cur;
    i32     sel_side;
} NoteDiffUxState;

static NoteDiffUxState g_ndiff_ux_slots[NDIFF_UX_SLOTS];
static u64             g_ndiff_ux_seq = 0u;

void note_diff_ux_forget(const NoteDiffView *dv) {
    if (!dv) return;
    for (i32 i = 0; i < NDIFF_UX_SLOTS; ++i) {
        if (g_ndiff_ux_slots[i].dv == dv) {
            mem_zero(&g_ndiff_ux_slots[i], sizeof(NoteDiffUxState));
        }
    }
}

static NoteDiffUxState *note_diff_ux_get(const NoteDiffView *dv, b32 create) {
    if (!dv) return 0;
    i32 free_i = IDX_NONE;
    i32 old_i = 0;
    for (i32 i = 0; i < NDIFF_UX_SLOTS; ++i) {
        if (g_ndiff_ux_slots[i].dv == dv) {
            g_ndiff_ux_slots[i].use_seq = ++g_ndiff_ux_seq;
            return &g_ndiff_ux_slots[i];
        }
        if (!g_ndiff_ux_slots[i].dv && free_i < 0) free_i = i;
        if (g_ndiff_ux_slots[i].use_seq < g_ndiff_ux_slots[old_i].use_seq) old_i = i;
    }
    if (!create) return 0;
    i32 idx = (free_i >= 0) ? free_i : old_i;
    mem_zero(&g_ndiff_ux_slots[idx], sizeof(NoteDiffUxState));
    g_ndiff_ux_slots[idx].dv = dv;
    g_ndiff_ux_slots[idx].use_seq = ++g_ndiff_ux_seq;
    g_ndiff_ux_slots[idx].cur_match_idx = IDX_NONE;
    g_ndiff_ux_slots[idx].cur_match_vrow = IDX_NONE;
    g_ndiff_ux_slots[idx].sel_anchor = IDX_NONE;
    g_ndiff_ux_slots[idx].sel_cur = IDX_NONE;
    return &g_ndiff_ux_slots[idx];
}

static inline b32 note_diff_ux_find_open(const NoteDiffView *dv) {
    const NoteDiffUxState *ux = note_diff_ux_get(dv, 0);
    return (ux && ux->find_open) ? 1 : 0;
}

static isize note_diff_ux_find_ci(Str hay, Str needle, isize from) {
    if (needle.len <= 0 || hay.len < needle.len || from < 0) return IDX_NONE;
    isize lim = hay.len - needle.len;
    u8 n0 = ascii_lower(needle.data[0]);
    for (isize i = from; i <= lim; ++i) {
        if (ascii_lower(hay.data[i]) != n0) continue;
        b32 eq = 1;
        for (isize j = 1; j < needle.len; ++j) {
            if (ascii_lower(hay.data[i + j]) != ascii_lower(needle.data[j])) {
                eq = 0;
                break;
            }
        }
        if (eq) return i;
    }
    return IDX_NONE;
}

static b32 note_diff_ux_row_has_match(const NoteDiffView *dv, i32 vi, Str q, i32 *out_side) {
    if (!dv || vi < 0 || vi >= dv->vis_count || q.len <= 0) return 0;
    const NoteDiffVisRow *vr = &dv->vis[vi];
    if (vr->kind == DIFF_ROW_FOLD || vr->is_hunk_hdr) return 0;
    i32 ll = diff_line_h_to_idx0(vr->left_line);
    i32 rl = diff_line_h_to_idx0(vr->right_line);
    if (dv->unified) {
        b32 is_ins = (vr->kind == DIFF_ROW_INS) ? 1 : 0;
        Str ls = is_ins ? note_diff_side_line(&dv->right, rl) : note_diff_side_line(&dv->left, ll);
        if (note_diff_ux_find_ci(ls, q, 0) >= 0) {
            if (out_side) *out_side = is_ins ? 1 : 0;
            return 1;
        }
        return 0;
    }
    if (ll >= 0 && ll < dv->left.line_count && note_diff_ux_find_ci(note_diff_side_line(&dv->left, ll), q, 0) >= 0) {
        if (out_side) *out_side = 0;
        return 1;
    }
    if (rl >= 0 && rl < dv->right.line_count && note_diff_ux_find_ci(note_diff_side_line(&dv->right, rl), q, 0) >= 0) {
        if (out_side) *out_side = 1;
        return 1;
    }
    return 0;
}

static u64 note_diff_ux_calc_hash(const NoteDiffView *dv, Str q) {
    u64 h = hash64_str(q);
    h ^= (u64)(u32)dv->vis_count * NDIFF_UX_HASH_MIX;
    h ^= (u64)(dv->unified ? 1u : 0u) ^ ((u64)(dv->changes_only ? 2u : 0u));
    h ^= dv->left.tab_edit_gen ^ (dv->right.tab_edit_gen << 1);
    return h;
}

static void note_diff_ux_scroll_to_vrow(NoteDiffView *dv, i32 vrow) {
    if (!dv || vrow < 0 || vrow >= dv->vis_count) return;
    i32 vis = i32_max(1, dv->last_vis_rows > 0 ? dv->last_vis_rows : NDIFF_PAGE_MIN_ROWS);
    i32 max_sr = i32_max(0, dv->vis_count - vis);
    if (vrow < dv->scroll_row || vrow >= dv->scroll_row + vis) {
        note_diff_scroll_jump(dv, i32_max(0, vrow - vis / 2), max_sr);
    }
}

static b32 note_diff_ux_find_step(NoteDiffView *dv, NoteDiffUxState *ux, i32 dir) {
    if (!dv || !ux) return 0;
    Str q = textbox_str(&ux->find_box);
    ux->find_hash = note_diff_ux_calc_hash(dv, q);
    ux->match_count = 0;
    if (q.len <= 0 || dv->vis_count <= 0) {
        ux->cur_match_idx = IDX_NONE;
        ux->cur_match_vrow = IDX_NONE;
        return 0;
    }

    i32 first_v = IDX_NONE;
    i32 first_s = 0;
    i32 last_v = IDX_NONE;
    i32 last_s = 0;
    i32 pick_v = IDX_NONE;
    i32 pick_s = 0;
    i32 pick_mi = IDX_NONE;
    i32 cur_v = ux->cur_match_vrow;
    i32 anchor_v = (dir == 0) ? i32_max(0, dv->scroll_row) : cur_v;

    for (i32 vi = 0; vi < dv->vis_count; ++vi) {
        i32 side = 0;
        if (!note_diff_ux_row_has_match(dv, vi, q, &side)) continue;
        i32 mi = ux->match_count++;
        if (first_v < 0) {
            first_v = vi;
            first_s = side;
        }
        last_v = vi;
        last_s = side;
        if (dir == 0) {
            if (pick_v < 0 && vi >= anchor_v) {
                pick_v = vi;
                pick_s = side;
                pick_mi = mi;
            }
        } else if (dir > 0) {
            if (pick_v < 0 && (cur_v < 0 || vi > cur_v)) {
                pick_v = vi;
                pick_s = side;
                pick_mi = mi;
            }
        } else {
            if (cur_v >= 0 && vi < cur_v) {
                pick_v = vi;
                pick_s = side;
                pick_mi = mi;
            }
        }
    }
    if (ux->match_count <= 0) {
        ux->cur_match_idx = IDX_NONE;
        ux->cur_match_vrow = IDX_NONE;
        return 0;
    }
    if (pick_v < 0) {
        if (dir < 0) {
            pick_v = last_v;
            pick_s = last_s;
            pick_mi = ux->match_count - 1;
        } else {
            pick_v = first_v;
            pick_s = first_s;
            pick_mi = 0;
        }
    }
    ux->cur_match_idx = pick_mi;
    ux->cur_match_vrow = pick_v;
    ux->cur_match_side = pick_s;
    note_diff_ux_scroll_to_vrow(dv, pick_v);
    return 1;
}

static void note_diff_ux_sync_find(NoteDiffView *dv, NoteDiffUxState *ux) {
    if (!dv || !ux || !ux->find_open) return;
    u64 h = note_diff_ux_calc_hash(dv, textbox_str(&ux->find_box));
    if (h != ux->find_hash) (void)note_diff_ux_find_step(dv, ux, 0);
}

static b32 note_diff_ux_copy_selected(NoteApp *app, const NoteDiffView *dv, const NoteDiffUxState *ux) {
    if (!app || !dv || dv->vis_count <= 0) return 0;
    if (!ux || !ux->has_sel || ux->sel_anchor < 0 || ux->sel_cur < 0) {
        note_app_set_status(app, "No diff rows selected");
        return 0;
    }
    i32 s0 = i32_clamp(0, i32_min(ux->sel_anchor, ux->sel_cur), dv->vis_count - 1);
    i32 s1 = i32_clamp(s0, i32_max(ux->sel_anchor, ux->sel_cur), dv->vis_count - 1);
    NoteTblDynBuf buf = { 0, 0, 0, (isize)NDIFF_COPY_MAX_BYTES, 0 };
    i32 copied = 0;
    for (i32 vi = s0; vi <= s1 && !buf.failed; ++vi) {
        const NoteDiffVisRow *vr = &dv->vis[vi];
        if (vr->kind == DIFF_ROW_FOLD || vr->is_hunk_hdr) continue;
        i32 ll = diff_line_h_to_idx0(vr->left_line);
        i32 rl = diff_line_h_to_idx0(vr->right_line);
        Str line = STR_EMPTY;
        b32 has_line = 0;
        if (dv->unified) {
            if (vr->kind == DIFF_ROW_INS && rl >= 0 && rl < dv->right.line_count) {
                line = note_diff_side_line(&dv->right, rl);
                has_line = 1;
            } else if (ll >= 0 && ll < dv->left.line_count) {
                line = note_diff_side_line(&dv->left, ll);
                has_line = 1;
            }
        } else if (ux->sel_side == 1) {
            if (rl >= 0 && rl < dv->right.line_count) {
                line = note_diff_side_line(&dv->right, rl);
                has_line = 1;
            }
        } else {
            if (ll >= 0 && ll < dv->left.line_count) {
                line = note_diff_side_line(&dv->left, ll);
                has_line = 1;
            }
        }
        if (!has_line) continue;
        if (copied > 0) note_tbl_common_buf_byte(&buf, '\n');
        if (line.len > 0) note_tbl_common_buf_push(&buf, line.data, line.len);
        copied++;
    }
    if (copied > 0 && !buf.failed) {
        os_clipboard_set(buf.data ? str_make(buf.data, buf.len) : STR_EMPTY);
        note_app_set_status_fmt(app, "Copied %d diff line%s", copied, copied == 1 ? "" : "s");
    } else if (copied <= 0) {
        note_app_set_status(app, "No diff lines on selected side");
    }
    os_mem_free(buf.data);
    return (copied > 0 && !buf.failed) ? 1 : 0;
}

static void note_diff_handle_body_click(NoteUi *ui, NoteDiffView *dv, i32 vi, i32 side,
                                        i32 line_idx, i32 hunk_idx, NoteDiffBodyAct *act) {
    NoteDiffUxState *ux = note_diff_ux_get(dv, 1);
    if (ux) {
        ux->find_focused = 0;
        b32 shift = (ui->f.inp && (ui->f.inp->mods & OS_MOD_SHIFT) != 0u) ? 1 : 0;
        if (shift && ux->has_sel && ux->sel_anchor >= 0) {
            ux->sel_cur = vi;
        } else {
            ux->has_sel = 1;
            ux->sel_anchor = vi;
            ux->sel_cur = vi;
            ux->sel_side = side;
        }
    }
    if (hunk_idx >= 0 && hunk_idx < dv->hunk_count) dv->cur_hunk = diff_hunk_h_from_idx0(hunk_idx);
    f64 dt = ui->now_sec - dv->last_click_t;
    if (dv->last_click_row == vi && dv->last_click_side == side && dt >= 0.0 && dt <= NE_DBLCLK_SEC && line_idx >= 0) {
        const NoteDiffSide *s = (side == 0) ? &dv->left : &dv->right;
        if (s->kind == DIFF_SRC_TAB && s->tab_uid != 0 &&
            note_app_find_tab_by_uid(ui->app, s->tab_uid) >= 0) {
            dv->last_click_row = IDX_NONE;
            act->jump_tab_uid = s->tab_uid;
            act->jump_line = line_idx;
            return;
        }
    }
    dv->last_click_row = vi;
    dv->last_click_side = side;
    dv->last_click_t = ui->now_sec;
    *ui->f.needs_redraw = 1;
}

static void note_diff_ux_draw_find_spans(SwCanvas *c, const ThemePalette *th, const NoteDiffUxState *ux,
                                         i32 vi, i32 side, Str line_s, i32 bx, i32 ry, i32 lh, i32 fpx, i32 tab_w) {
    if (!ux || !ux->find_open || ux->find_box.len <= 0 || line_s.len <= 0) return;
    Str q = textbox_str(&ux->find_box);
    isize pos = 0;
    i32 cur_b = 0;
    i32 cur_x = 0;
    b32 is_cur_row = (vi == ux->cur_match_vrow && (side < 0 || side == ux->cur_match_side)) ? 1 : 0;
    for (i32 hits = 0; hits < NDIFF_MATCH_MAX_LINE; ++hits) {
        isize found = note_diff_ux_find_ci(line_s, q, pos);
        if (found < 0) break;
        i32 s0 = (i32)found;
        i32 s1 = (i32)(found + q.len);
        if (s0 > cur_b) {
            cur_x += note_measure_span_px(line_s, cur_b, s0, cur_x, OS_FONT_MONO, fpx, tab_w);
            cur_b = s0;
        }
        i32 x0 = bx + cur_x;
        cur_x += note_measure_span_px(line_s, cur_b, s1, cur_x, OS_FONT_MONO, fpx, tab_w);
        cur_b = s1;
        Color mc = (is_cur_row && hits == 0) ? th->find_cur_bg : th->find_match_bg;
        draw_rect_fill(c, rect_make(x0, ry, i32_max(2, (bx + cur_x) - x0), lh), mc);
        pos = found + q.len;
    }
}

static void note_diff_ux_draw_row_sel(SwCanvas *c, const ThemePalette *th, const NoteDiffUxState *ux,
                                      i32 vi, i32 side, Rect row_r) {
    if (!ux || !ux->has_sel || ux->sel_anchor < 0 || ux->sel_cur < 0) return;
    if (side >= 0 && side != ux->sel_side) return;
    i32 s0 = i32_min(ux->sel_anchor, ux->sel_cur);
    i32 s1 = i32_max(ux->sel_anchor, ux->sel_cur);
    if (vi < s0 || vi > s1) return;
    draw_rect_fill(c, row_r, rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, NDIFF_SEL_ALPHA));
    draw_rect_fill(c, rect_make(row_r.x, row_r.y, NDIFF_SEL_BAR_W, row_r.h), th->accent_bg);
}

static void note_diff_ux_draw_find_bar(NoteUi *ui, NoteDiffView *dv, Rect find_r) {
    NoteDiffUxState *ux = note_diff_ux_get(dv, 1);
    if (!ux || !ux->find_open || find_r.w <= 0 || find_r.h <= 0) return;
    note_diff_ux_sync_find(dv, ux);
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, ui->app->tw.font_ui_xs);
    i32 pad_x = ui_sc(z, NDIFF_FIND_PAD_DP, NDIFF_FIND_PAD_MIN);
    i32 gap = ui_sc(z, NDIFF_FIND_GAP_DP, NDIFF_FIND_GAP_MIN);
    i32 bpad = ui_sc(z, NDIFF_BTN_PAD_DP, NDIFF_BTN_PAD_MIN);

    note_surface_begin(c, NOTE_WT_CHROME_BAR, STR("diff_find"), find_r, UI_WF_NONE);
    draw_rect_fill(c, find_r, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(find_r, 1), th->bar_border);
    Rect rem = rect_pad_xy(rect_make(find_r.x, find_r.y, find_r.w, i32_max(1, find_r.h - 1)), pad_x, 2);

    i32 close_w = i32_max(rem.h, NDIFF_FIND_H_MIN);
    if (rem.w >= close_w) {
        if (ui_icon_button(&ui->f, rect_cut_right(&rem, close_w), DRAW_ICON_CLOSE, 1, 0, 0, 0).clicked) {
            ux->find_open = 0;
            ux->find_focused = 0;
            *ui->f.needs_redraw = 1;
            note_surface_end(c);
            return;
        }
        (void)rect_cut_right(&rem, gap);
    }

    i32 tb_w = i32_clamp(NDIFF_FIND_TB_MIN_W, ui_sc(z, NDIFF_FIND_TB_W_DP, NDIFF_FIND_TB_MIN_W),
                         i32_min(NDIFF_FIND_TB_MAX_W, i32_max(NDIFF_FIND_TB_MIN_W, rem.w / 2)));
    if (rem.w >= tb_w) {
        Rect tb_r = rect_cut_left(&rem, tb_w);
        if (ui_textbox(&ui->f, tb_r, &ux->find_box, STR("Find in diff\xE2\x80\xA6"), ux->find_focused)) {
            ux->find_focused = 1;
            ui->app->focus = FOCUS_EDITOR;
            ui->app->anchors.textbox_clicked = 1;
            *ui->f.needs_redraw = 1;
        }
        (void)rect_cut_left(&rem, gap);
    }

    i32 prev_w = os_text_width(OS_FONT_REGULAR, f11, STR("Prev")) + bpad * 2;
    if (rem.w >= prev_w) {
        if (ui_button(&ui->f, rect_cut_left(&rem, prev_w), STR("Prev"), f11, ux->match_count > 0, 0, 0, 0).clicked) {
            (void)note_diff_ux_find_step(dv, ux, -1);
            *ui->f.needs_redraw = 1;
        }
        (void)rect_cut_left(&rem, gap);
    }

    i32 next_w = os_text_width(OS_FONT_REGULAR, f11, STR("Next")) + bpad * 2;
    if (rem.w >= next_w) {
        if (ui_button(&ui->f, rect_cut_left(&rem, next_w), STR("Next"), f11, ux->match_count > 0, 0, 0, 0).clicked) {
            (void)note_diff_ux_find_step(dv, ux, 1);
            *ui->f.needs_redraw = 1;
        }
        (void)rect_cut_left(&rem, gap);
    }

    if (ux->find_box.len > 0 && rem.w > pad_x * 2) {
        char mbuf[NDIFF_FIND_BADGE_CAP];
        if (ux->match_count > 0) {
            cstr_fmt(mbuf, (isize)sizeof(mbuf), "%d/%d", i32_max(1, ux->cur_match_idx + 1), ux->match_count);
        } else {
            cstr_copy_cstr(mbuf, (isize)sizeof(mbuf), "0 matches");
        }
        Str ms = str_from_cstr(mbuf);
        OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, f11);
        canvas_push_clip(c, rem);
        draw_text(c, OS_FONT_REGULAR, f11, rem.x, rem.y + (rem.h - fm.line_height) / 2,
                  ms, ux->match_count > 0 ? th->muted_text : th->danger_fg);
        canvas_pop_clip(c);
    }
    note_surface_end(c);
}

void note_diff_handle_keys(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw) {
    NoteDiffView *dv = note_diff_get(app);
    if (!app || !inp || !dv || !dv->active) return;
    if (inp->key_count <= 0 && inp->text_len <= 0) return;

    NoteDiffUxState *ux = note_diff_ux_get(dv, 1);
    b32 changed = 0;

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
                note_diff_ux_sync_find(dv, ux);
            } else if (!ux->find_focused) {
                ux->find_focused = 1;
                textbox_select_all(&ux->find_box);
            } else {
                ux->find_open = 0;
                ux->find_focused = 0;
            }
            if (out_redraw) *out_redraw = 1;
            return;
        }
        if (k == OS_KEY_ESCAPE && ux && ux->find_open) {
            ux->find_open = 0;
            ux->find_focused = 0;
            if (out_redraw) *out_redraw = 1;
            return;
        }
        if (k == OS_KEY_F3 && !ctrl && !alt && ux && ux->find_open) {
            (void)note_diff_ux_find_step(dv, ux, shift ? -1 : 1);
            if (out_redraw) *out_redraw = 1;
            return;
        }
    }

    if (ux && ux->find_open && ux->find_focused) {
        b32 submit = 0;
        b32 tb_ch = textbox_handle_input(&ux->find_box, inp, &app->frame, &submit);
        if (tb_ch) {
            (void)note_diff_ux_find_step(dv, ux, 0);
            changed = 1;
        }
        if (submit) {
            b32 back = 0;
            for (isize i = 0; i < inp->key_count; ++i) {
                if (inp->keys[i].key == OS_KEY_RETURN && (inp->keys[i].mods & OS_MOD_SHIFT) != 0u) back = 1;
            }
            (void)note_diff_ux_find_step(dv, ux, back ? -1 : 1);
            changed = 1;
        }
        if (changed && out_redraw) *out_redraw = 1;
        return;
    }

    i32 lh = i32_max(1, editor_line_height(app));
    i32 vis = i32_max(1, dv->last_vis_rows > 0 ? dv->last_vis_rows : NDIFF_PAGE_MIN_ROWS);
    i32 max_sr = i32_max(0, dv->vis_count - vis);
    i32 page = i32_max(NDIFF_PAGE_MIN_ROWS, vis - 2);
    i32 hstep = ui_sc(editor_dpi(app), (f32)NE_HSCROLL_STEP_PX, NDIFF_HSCROLL_MIN);

    for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 shift = (m & OS_MOD_SHIFT) != 0u;
        b32 alt = (m & OS_MOD_ALT) != 0u;
        b32 ctrl = (m & OS_MOD_CTRL) != 0u;
        if (ctrl && !shift && !alt && k == OS_KEY_C) {
            (void)note_diff_ux_copy_selected(app, dv, ux);
        } else if (alt && !ctrl && !shift && (k == OS_KEY_RIGHT || k == OS_KEY_LEFT)) {
            i32 hi = diff_hunk_h_to_idx0(dv->cur_hunk);
            if (hi < 0 && dv->hunk_count > 0) hi = 0;
            if (hi >= 0 && hi < dv->hunk_count) {
                (void)note_diff_apply_hunk(app, hi, (k == OS_KEY_RIGHT) ? 1 : 0, now_sec);
            }
        } else if ((k == OS_KEY_F7 && !shift && !ctrl && !alt) || (k == OS_KEY_DOWN && alt && !ctrl)) {
            (void)note_diff_step_hunk(app, 1);
        } else if ((k == OS_KEY_F7 && shift && !ctrl && !alt) || (k == OS_KEY_UP && alt && !ctrl)) {
            (void)note_diff_step_hunk(app, -1);
        } else if (k == OS_KEY_UP || k == OS_KEY_DOWN) {
            i32 dir = (k == OS_KEY_DOWN) ? 1 : -1;
            if (app->scroll_smooth) {
                dv->scroll_rem_px = f32_clamp(-(f32)NE_SCROLL_MAX_REM_PX,
                                              dv->scroll_rem_px + (f32)(dir * NDIFF_KEY_SCROLL_ROWS * lh),
                                              (f32)NE_SCROLL_MAX_REM_PX);
            } else {
                note_diff_scroll_jump(dv, dv->scroll_row + dir * NDIFF_KEY_SCROLL_ROWS, max_sr);
            }
        } else if (k == OS_KEY_PAGE_UP || k == OS_KEY_PAGE_DOWN) {
            note_diff_scroll_jump(dv, dv->scroll_row + (k == OS_KEY_PAGE_DOWN ? page : -page), max_sr);
        } else if (k == OS_KEY_HOME || k == OS_KEY_END) {
            note_diff_scroll_jump(dv, (k == OS_KEY_END) ? max_sr : 0, max_sr);
        } else if (k == OS_KEY_LEFT || k == OS_KEY_RIGHT) {
            dv->scroll_x = i32_max(0, dv->scroll_x + (k == OS_KEY_RIGHT ? hstep : -hstep));
        } else {
            continue;
        }
        changed = 1;
    }
    if (changed && out_redraw) *out_redraw = 1;
}

/* ---- Public Test / Inspection Hooks ---- */

b32 note_diff_ux_query_state(const NoteApp *app, b32 *out_find_open, i32 *out_match_count,
                             i32 *out_cur_vrow, i32 *out_sel_lo, i32 *out_sel_hi) {
    const NoteDiffView *dv = note_diff_get(app);
    const NoteDiffUxState *ux = note_diff_ux_get(dv, 0);
    if (!dv || !ux) return 0;
    if (out_find_open) *out_find_open = ux->find_open;
    if (out_match_count) *out_match_count = ux->match_count;
    if (out_cur_vrow) *out_cur_vrow = ux->cur_match_vrow;
    if (out_sel_lo) *out_sel_lo = ux->has_sel ? i32_min(ux->sel_anchor, ux->sel_cur) : IDX_NONE;
    if (out_sel_hi) *out_sel_hi = ux->has_sel ? i32_max(ux->sel_anchor, ux->sel_cur) : IDX_NONE;
    return 1;
}

void note_diff_ux_set_selection(NoteApp *app, i32 anchor_vrow, i32 cur_vrow, i32 side) {
    NoteDiffView *dv = note_diff_get(app);
    NoteDiffUxState *ux = note_diff_ux_get(dv, 1);
    if (!dv || !ux) return;
    ux->has_sel = (anchor_vrow >= 0 && cur_vrow >= 0) ? 1 : 0;
    ux->sel_anchor = anchor_vrow;
    ux->sel_cur = cur_vrow;
    ux->sel_side = side;
    ux->find_focused = 0;
}
