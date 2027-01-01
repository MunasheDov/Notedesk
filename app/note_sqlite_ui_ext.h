#pragma once
/* app/note_sqlite_ui_ext.h — SQLite Workbench Ctrl+F Filter, Scrollable DDL,
 * 10,000-Row Truncation Banner & Per-Edit Unstage (Pure C11).
 * Included by app/note_sqlite_view.h. Zero libc/POSIX, Win64 -Wstack-usage=4096 safe. */

enum {
    NSQLE_EXT_SLOTS      = 4,
    NSQLE_TRUNC_HEX      = 0xD29922u,
    NSQLE_TRUNC_BG_A     = 36,
    NSQLE_TRUNC_BANNER_H = 22,
};

static const f32 NSQLE_TRUNC_BANNER_DP = 22.0f;
static const f32 NSQLE_SCROLL_HALF     = 0.5f;

typedef struct {
    const NoteSqliteState *sv;
    u64         use_seq;
    u16         sel_obj_raw;
    ScrollState ddl_scroll;
} NoteSqliteDdlScroll;

static NoteSqliteDdlScroll g_nsql_ddl_slots[NSQLE_EXT_SLOTS];
static u64                 g_nsql_ddl_seq = 0u;

static NoteSqliteDdlScroll *nsql_ext_ddl_scroll(const NoteSqliteState *sv) {
    if (!sv) return 0;
    i32 free_i = IDX_NONE;
    i32 old_i = 0;
    for (i32 i = 0; i < NSQLE_EXT_SLOTS; ++i) {
        if (g_nsql_ddl_slots[i].sv == sv) {
            g_nsql_ddl_slots[i].use_seq = ++g_nsql_ddl_seq;
            if (g_nsql_ddl_slots[i].sel_obj_raw != sv->sel_obj.v) {
                g_nsql_ddl_slots[i].sel_obj_raw = sv->sel_obj.v;
                mem_zero(&g_nsql_ddl_slots[i].ddl_scroll, sizeof(ScrollState));
            }
            return &g_nsql_ddl_slots[i];
        }
        if (!g_nsql_ddl_slots[i].sv && free_i < 0) free_i = i;
        if (g_nsql_ddl_slots[i].use_seq < g_nsql_ddl_slots[old_i].use_seq) old_i = i;
    }
    i32 idx = (free_i >= 0) ? free_i : old_i;
    mem_zero(&g_nsql_ddl_slots[idx], sizeof(NoteSqliteDdlScroll));
    g_nsql_ddl_slots[idx].sv = sv;
    g_nsql_ddl_slots[idx].sel_obj_raw = sv->sel_obj.v;
    g_nsql_ddl_slots[idx].use_seq = ++g_nsql_ddl_seq;
    return &g_nsql_ddl_slots[idx];
}

/* ---- Per-Edit Unstage ---- */

static b32 nsql_ext_unstage_edit(NoteApp *app, NoteSqliteState *sv) {
    if (!sv || sv->pending_count <= 0) return 0;
    i32 idx = sv->pending_count - 1;
    for (i32 i = sv->pending_count - 1; i >= 0; --i) {
        const NoteSqlitePending *p = &sv->pending[i];
        if (p->op == NSQL_OP_UPDATE && p->row_idx == sv->grid.cur_row && p->col_idx == sv->grid.cur_col) {
            idx = i;
            break;
        }
        if (p->op == NSQL_OP_DELETE && p->row_idx == sv->grid.cur_row) {
            idx = i;
            break;
        }
    }
    os_mem_free(sv->pending[idx].sql);
    os_mem_free(sv->pending[idx].new_val);
    for (i32 i = idx + 1; i < sv->pending_count; ++i) {
        sv->pending[i - 1] = sv->pending[i];
    }
    sv->pending_count--;
    if (app) {
        if (sv->pending_count > 0) {
            note_app_set_status_fmt(app, "Unstaged edit (%d pending)", sv->pending_count);
        } else {
            note_app_set_status(app, "Unstaged last edit");
        }
    }
    return 1;
}

/* ---- Pending Controls & 10,000-Row Truncation Pill ---- */

static void nsql_ext_draw_pending_controls(NoteUi *ui, NoteSqliteState *sv, Rect *row, const NoteSqliteMetrics *m) {
    if (!sv || sv->pending_count <= 0) return;
    SwCanvas *c = ui->f.c;
    Str ps = str_fmt(&ui->app->frame, "Pending: %d", sv->pending_count);
    i32 pw = os_text_width(OS_FONT_BOLD, m->f11, ps) + m->pad * 2;
    if (row->w >= pw + m->gap) {
        Rect pr = rect_cut_left(row, pw);
        (void)rect_cut_left(row, m->gap);
        draw_rect_fill(c, pr, rgba(ui->th->accent_bg.r, ui->th->accent_bg.g, ui->th->accent_bg.b, NSQL_PENDING_BG_A));
        nsql_draw_ell_text(c, pr, m->pad, OS_FONT_BOLD, m->f11, ps, ui->th->text);
        nsql_tip_rect(ui, pr, STR("Uncommitted edits staged in Safe Mode"));
    }
    if (nsql_bar_btn(ui, row, m->gap, m->f11, STR("Commit"), 1, 1, 1, "Commit all staged changes to the database")) {
        (void)nsql_commit_pending(ui->app, sv, ui->now_sec);
    }
    if (nsql_bar_btn(ui, row, m->gap, m->f11, STR("Undo Edit"), 1, 0, 0, "Unstage selected or most recent staged edit")) {
        (void)nsql_ext_unstage_edit(ui->app, sv);
    }
    if (nsql_bar_btn(ui, row, m->gap, m->f11, STR("Rollback"), 1, 0, 0, "Discard all staged pending changes")) {
        nsql_clear_pending(sv);
        note_app_set_status(ui->app, "Rolled back staged edits");
    }
}

static b32 nsql_ext_draw_trunc_pill(NoteUi *ui, const NoteSqliteState *sv, Rect *row, const NoteSqliteMetrics *m) {
    if (!sv || sv->res.row_count < (i64)NSQL_MAX_ROWS) return 0;
    Str lbl = STR("Showing first 10,000 rows");
    i32 pw = os_text_width(OS_FONT_BOLD, m->f11, lbl) + m->pad * 2;
    if (row->w < pw + m->gap) return 0;
    Rect pr = rect_cut_right(row, pw);
    if (row->w >= m->gap) (void)rect_cut_right(row, m->gap);
    Color amb = rgb_hex(NSQLE_TRUNC_HEX);
    draw_rect_fill(ui->f.c, pr, rgba(amb.r, amb.g, amb.b, NSQLE_TRUNC_BG_A));
    draw_rect_outline(ui->f.c, pr, amb, 1);
    nsql_draw_ell_text(ui->f.c, pr, m->pad, OS_FONT_BOLD, m->f11, lbl, amb);
    nsql_tip_rect(ui, pr, STR("Result truncated at 10,000 rows \xE2\x80\x94 refine Filter or SQL WHERE/LIMIT"));
    return 1;
}

static void nsql_ext_maybe_draw_trunc_banner(NoteUi *ui, const NoteSqliteState *sv, Rect *io_rem, b32 already_drawn) {
    if (already_drawn || !sv || sv->show_ddl || sv->res.row_count < (i64)NSQL_MAX_ROWS) return;
    i32 bh = ui_sc(ui->f.scale, NSQLE_TRUNC_BANNER_DP, NSQLE_TRUNC_BANNER_H);
    if (io_rem->h <= bh + NSQL_ROW_MIN_H) return;
    Rect br = rect_cut_top(io_rem, bh);
    NoteSqliteMetrics m = nsql_metrics(ui);
    Color amb = rgb_hex(NSQLE_TRUNC_HEX);
    draw_rect_fill(ui->f.c, br, rgba(amb.r, amb.g, amb.b, NSQLE_TRUNC_BG_A));
    draw_rect_fill(ui->f.c, rect_get_bottom(br, 1), amb);
    nsql_draw_ell_text(ui->f.c, br, m.pad, OS_FONT_BOLD, m.f11, STR("Showing first 10,000 rows"), amb);
}

/* ---- Scrollable DDL Inspector ---- */

static void nsql_draw_ddl_view(NoteUi *ui, NoteSqliteState *sv, Rect main_r) {
    SwCanvas *c = ui->f.c;
    NoteSqliteMetrics m = nsql_metrics(ui);
    i32 lh = i32_max(NSQL_DDL_LINE_MIN_H, os_font_metrics(OS_FONT_MONO, m.f12).line_height + 2);
    note_surface_begin(c, NOTE_WT_DOCK_PANEL, STR("sqlite_ddl"), main_r, UI_WF_NONE);
    draw_rect_fill(c, main_r, ui->th->bg);
    Rect rem = main_r;
    Rect hrow = nsql_cut_hdr_row(c, ui->th, &rem, m.hdr_h, m.pad);
    const char *ddl_c = (sql_obj_h_is_valid(sv->sel_obj) && (i32)sv->sel_obj.v - 1 < sv->obj_count)
                            ? sv->objs[sv->sel_obj.v - 1].ddl
                            : "";
    Str ddl_s = ddl_c[0] ? str_from_cstr(ddl_c) : STR("-- No schema definition available");
    if (nsql_bar_btn(ui, &hrow, m.gap, m.f11, STR("Copy DDL"), ddl_c[0] != 0, 0, 0, "Copy CREATE SQL statement to clipboard")) {
        os_clipboard_set(ddl_s);
        note_app_set_status(ui->app, "Copied DDL to clipboard");
    }
    if (nsql_bar_btn(ui, &hrow, m.gap, m.f11, STR("Data Grid"), 1, 0, 0, "Return to table data grid view")) {
        sv->show_ddl = 0;
    }

    i32 pad = i32_max(NSQL_DDL_PAD_MIN, m.pad);
    i32 line_cnt = 0;
    for (Str cur = ddl_s; cur.len > 0;) {
        Cut lc = str_cut(cur, '\n');
        line_cnt++;
        cur = lc.ok ? lc.tail : STR_EMPTY;
    }
    f32 content_h = (f32)(line_cnt * lh + pad * 2);
    f32 max_s = f32_max(0.0f, content_h - (f32)rem.h);
    NoteSqliteDdlScroll *dsc = nsql_ext_ddl_scroll(sv);
    if (dsc) {
        (void)ui_scroll_wheel_step(&dsc->ddl_scroll, ui->f.inp, rem, max_s, (f32)(lh * NSQL_WHEEL_ROWS),
                                   note_effective_scroll_speed(ui->app), ui->f.dt, ui->app->scroll_smooth,
                                   ui->f.allow_input, &ui->app->animating, ui->f.needs_redraw);
        if (max_s > 1.0f) {
            Rect sb_r = rect_cut_right(&rem, ui_sc(ui->f.scale, ui->app->tw.sbar_w, NSQL_SB_MIN_W));
            ui_scrollbar(&ui->f, sb_r, content_h, (f32)rem.h, &dsc->ddl_scroll);
        } else {
            dsc->ddl_scroll.cur_y = 0.0f;
            dsc->ddl_scroll.target_y = 0.0f;
            dsc->ddl_scroll.dragging_bar = 0;
        }
    }

    i32 scroll_px = dsc ? (i32)(dsc->ddl_scroll.cur_y + NSQLE_SCROLL_HALF) : 0;
    Rect tr = rect_pad(rem, pad);
    canvas_push_clip(c, tr);
    i32 draw_y = tr.y - scroll_px;
    for (Str cur = ddl_s; cur.len > 0; draw_y += lh) {
        Cut lc = str_cut(cur, '\n');
        cur = lc.ok ? lc.tail : STR_EMPTY;
        if (draw_y + lh <= tr.y) continue;
        if (draw_y >= tr.y + tr.h) break;
        char eb[NSQL_ERR_CAP];
        Str fit = ui_ellipsize_text(nsql_strip_cr(lc.head), OS_FONT_MONO, m.f12, i32_max(1, tr.w), eb, (isize)sizeof(eb));
        if (fit.len > 0) draw_text(c, OS_FONT_MONO, m.f12, tr.x, draw_y, fit, ui->th->text);
    }
    canvas_pop_clip(c);
    note_surface_end(c);
}

/* ---- Ctrl+F -> Filter Focus Shortcut ---- */

static b32 nsql_ext_handle_shortcut(NoteApp *app, NoteSqliteState *sv, const OS_Input *inp, b32 *out_redraw) {
    if (!app || !sv || !inp || inp->ime_active) return 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        if (k == OS_KEY_F && (m & OS_MOD_CTRL) != 0u && (m & (OS_MOD_ALT | OS_MOD_SHIFT)) == 0u) {
            sv->sub_focus = NSQL_FOCUS_FILTER;
            textbox_select_all(&sv->filter_box);
            app->focus = FOCUS_EDITOR;
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
    }
    return 0;
}

/* ---- Public Test Hooks ---- */

b32 note_sqlite_ext_query_state(NoteApp *app, NoteTab *tab, u8 *out_sub_focus, i32 *out_pending_count) {
    NoteSqliteState *sv = nsql_ensure_state(app, tab);
    if (!sv) return 0;
    if (out_sub_focus) *out_sub_focus = sv->sub_focus;
    if (out_pending_count) *out_pending_count = sv->pending_count;
    return 1;
}

b32 note_sqlite_ext_test_unstage(NoteApp *app, NoteTab *tab) {
    NoteSqliteState *sv = nsql_ensure_state(app, tab);
    if (!sv) return 0;
    return nsql_ext_unstage_edit(app, sv);
}

b32 note_sqlite_ext_stage_dummy(NoteApp *app, NoteTab *tab, i64 row, i32 col, Str val) {
    NoteSqliteState *sv = nsql_ensure_state(app, tab);
    if (!sv) return 0;
    NoteExpBuf q = {0};
    note_exp_buf_cstr(&q, "UPDATE t SET c = 'x'");
    return nsql_stage_stmt(sv, NSQL_OP_UPDATE, row, col, 0, val, &q);
}
