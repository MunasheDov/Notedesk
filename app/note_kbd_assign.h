#pragma once

/*
 * app/note_kbd_assign.h — Blender-Style Right-Click Floating Hotkey Assigner (Pure C11).
 * Included once by app/note_views_dock.h (via app/note_views.c).
 * Heap-allocated state on app->kbd_assign; zero libc/POSIX, Win64 stack safe, verify-ui clean.
 */

enum {
    KBA_MOD_MASK      = OS_MOD_SHIFT | OS_MOD_CTRL | OS_MOD_ALT,
    KBA_FMT_CAP       = 64,
    KBA_HDR_CAP       = 160,
    KBA_MIN_W         = 200,
    KBA_MAX_W         = 320,
    KBA_PAD_MIN       = 5,
    KBA_HDR_MIN_H     = 20,
    KBA_ROW_MIN_H     = 22,
    KBA_CAP_MIN_H     = 34,
    KBA_GAP_MIN       = 4,
    KBA_CLAMP_MARGIN  = 6,
    KBA_EDGE_PAD      = 12,
    KBA_SHADOW_LAYERS = 3,
    KBA_SHADOW_ALPHA  = 56,
    KBA_CAP_BG_ALPHA  = 34,
};

static const f32 KBA_W_DP     = 248.0f;
static const f32 KBA_PAD_DP   = 6.0f;
static const f32 KBA_HDR_DP   = 24.0f;
static const f32 KBA_ROW_DP   = 25.0f;
static const f32 KBA_CAP_DP   = 40.0f;
static const f32 KBA_GAP_DP   = 4.0f;

typedef struct {
    b32 open;
    b32 capturing;
    b32 just_opened;
    u32 cmd_id;
    i32 anchor_x;
    i32 anchor_y;
} NoteKbdAssignState;

static const NoteCmdDef *note_kba_find_cmd(u32 cmd_id) {
    if (cmd_id == CMD_NONE) return 0;
    isize cmd_count = 0;
    const NoteCmdDef *table = note_commands_table(&cmd_count);
    for (isize i = 0; i < cmd_count; ++i) {
        if (table[i].id == cmd_id) return &table[i];
    }
    return 0;
}

static void note_kba_persist_config(NoteApp *app) {
    if (!app || app->no_config) return;
    note_app_mark_config_dirty(app, 1, app->last_time_sec);
    if (note_app_save_config(app)) {
        app->config_save_state = CFG_SAVE_CLEAN;
        app->config_save_at = 0.0;
    }
}

void note_kbd_assign_open(NoteApp *app, u32 cmd_id, i32 x, i32 y) {
    if (!app || !note_kba_find_cmd(cmd_id)) return;
    if (app->popover != POP_NONE) note_app_close_popover(app, 0);
    if (!app->kbd_assign) {
        app->kbd_assign = os_mem_calloc(1, sizeof(NoteKbdAssignState));
        if (!app->kbd_assign) return;
    }
    NoteKbdAssignState *st = (NoteKbdAssignState *)app->kbd_assign;
    st->open = 1;
    st->capturing = 0;
    st->just_opened = 1;
    st->cmd_id = cmd_id;
    st->anchor_x = x;
    st->anchor_y = y;
    app->popover = POP_CONTEXT;
    app->ctx_kind = CTX_NONE;
    app->fast_paint.valid = 0;
    app->pop_fast_paint.valid = 0;
    app->immediate_redraw = 1;
}

void note_kbd_assign_close(NoteApp *app) {
    if (!app || !app->kbd_assign) return;
    NoteKbdAssignState *st = (NoteKbdAssignState *)app->kbd_assign;
    st->open = 0;
    st->capturing = 0;
    st->just_opened = 0;
    st->cmd_id = CMD_NONE;
    if (app->popover == POP_CONTEXT && app->ctx_kind == CTX_NONE) {
        app->popover = POP_NONE;
    }
    app->fast_paint.valid = 0;
    app->pop_fast_paint.valid = 0;
}

b32 note_kbd_assign_is_open(const NoteApp *app) {
    if (!app || !app->kbd_assign) return 0;
    const NoteKbdAssignState *st = (const NoteKbdAssignState *)app->kbd_assign;
    return st->open ? 1 : 0;
}

void note_kbd_assign_free(NoteApp *app) {
    if (!app || !app->kbd_assign) return;
    os_mem_free(app->kbd_assign);
    app->kbd_assign = 0;
}

b32 note_kbd_assign_handle_key(NoteApp *app, const OS_Input *inp, b32 *out_redraw) {
    if (!app || !inp || !app->kbd_assign) return 0;
    NoteKbdAssignState *st = (NoteKbdAssignState *)app->kbd_assign;
    if (!st->open) return 0;

    if (inp->key_count <= 0) {
        return (st->capturing && inp->text_len > 0) ? 1 : 0;
    }

    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods & (u32)KBA_MOD_MASK;
        if (k == OS_KEY_NONE) continue;

        if (!st->capturing) {
            if (k == OS_KEY_ESCAPE) {
                note_kbd_assign_close(app);
                if (out_redraw) *out_redraw = 1;
            }
            return 1;
        }

        if (k == OS_KEY_ESCAPE && m == 0u) {
            st->capturing = 0;
            note_app_set_status(app, "Shortcut assignment cancelled");
            if (out_redraw) *out_redraw = 1;
            return 1;
        }

        char kbuf[KBA_FMT_CAP];
        Str fstr = note_keybinds_format(k, m, 0, kbuf, (isize)sizeof(kbuf));
        if (fstr.len <= 0) continue;

        u32 cid = st->cmd_id;
        const NoteCmdDef *def = note_kba_find_cmd(cid);
        if (def && def->key != OS_KEY_NONE &&
            def->key == k && (def->mods & (u32)KBA_MOD_MASK) == m) {
            note_keybinds_reset(app, cid);
        } else {
            note_keybinds_set(app, cid, k, m, 0);
        }
        note_kba_persist_config(app);

        const char *lbl = def ? def->label : "Command";
        u32 other_id = CMD_NONE;
        i32 ccnt = note_keybinds_conflict_count(app, cid, &other_id);
        const NoteCmdDef *odef = (ccnt > 0) ? note_kba_find_cmd(other_id) : 0;
        if (odef) {
            note_app_set_status_fmt(app, "Bound %s to %.*s (conflicts with %s)",
                                    lbl, (i32)fstr.len, fstr.cdata, odef->label);
        } else {
            note_app_set_status_fmt(app, "Bound %s to %.*s",
                                    lbl, (i32)fstr.len, fstr.cdata);
        }
        note_kbd_assign_close(app);
        if (out_redraw) *out_redraw = 1;
        return 1;
    }

    return 1;
}

void note_kbd_assign_draw(NoteUi *ui) {
    if (!ui || !ui->app || !ui->f.c || !ui->f.inp) return;
    NoteApp *app = ui->app;
    if (!app->kbd_assign) return;
    NoteKbdAssignState *st = (NoteKbdAssignState *)app->kbd_assign;
    if (!st->open) return;

    const NoteCmdDef *def = note_kba_find_cmd(st->cmd_id);
    if (!def) {
        note_kbd_assign_close(app);
        return;
    }

    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);

    i32 pad = ui_sc(z, KBA_PAD_DP, KBA_PAD_MIN);
    i32 hdr_h = ui_sc(z, KBA_HDR_DP, KBA_HDR_MIN_H);
    i32 row_h = ui_sc(z, KBA_ROW_DP, KBA_ROW_MIN_H);
    i32 cap_h = ui_sc(z, KBA_CAP_DP, KBA_CAP_MIN_H);
    i32 gap = ui_sc(z, KBA_GAP_DP, KBA_GAP_MIN);

    char sc_buf[KBA_FMT_CAP];
    Str sc = note_cmd_shortcut_label(app, def->id, sc_buf, (isize)sizeof(sc_buf));
    b32 is_bound = (sc.len > 0) ? 1 : 0;
    b32 has_override = note_keybinds_get(app, def->id, 0, 0, 0);

    Str hdr_raw = is_bound
                      ? str_fmt(&app->frame, "%s (%.*s)", def->label, (i32)sc.len, sc.cdata)
                      : str_fmt(&app->frame, "%s (unbound)", def->label);
    i32 text_w = os_text_width(OS_FONT_BOLD, f12, hdr_raw) + pad * 2 + gap * 2;
    i32 max_w = i32_min(ui_sc(z, (f32)KBA_MAX_W, KBA_MIN_W), i32_max(KBA_MIN_W, c->w - KBA_EDGE_PAD));
    i32 base_w = ui_sc(z, KBA_W_DP, KBA_MIN_W);
    i32 pw = i32_clamp(i32_min(base_w, max_w), text_w, max_w);

    i32 body_h = 0;
    if (st->capturing) {
        body_h = cap_h + gap + row_h;
    } else {
        i32 btn_n = 1 + (has_override ? 1 : 0) + (is_bound ? 1 : 0);
        body_h = btn_n * row_h + (btn_n - 1) * gap;
    }
    i32 ph = pad * 2 + hdr_h + gap + 1 + gap + body_h;
    Rect bounds = rect_make(0, 0, c->w, c->h);
    Rect pop_r = rect_clamp_in(rect_make(st->anchor_x, st->anchor_y, pw, ph),
                               bounds, KBA_CLAMP_MARGIN);

    b32 allow = !st->just_opened;
    st->just_opened = 0;
    if (allow && !ui_region_contains(pop_r, inp->mouse_x, inp->mouse_y) &&
        (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT])) {
        note_kbd_assign_close(app);
        app->immediate_redraw = 1;
        *ui->f.needs_redraw = 1;
        return;
    }

    UiFrame kbf = ui->f;
    kbf.allow_input = allow;

    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER + 1);
    note_surface_begin(c, NOTE_WT_POPOVER, STR("kbd_assign"), pop_r, UI_WF_NONE);
    draw_soft_shadow(c, pop_r, KBA_SHADOW_LAYERS, KBA_SHADOW_ALPHA);
    draw_rect_fill(c, pop_r, th->bar_bg);
    draw_rect_outline(c, pop_r, th->bar_border, 1);

    canvas_push_clip(c, rect_pad(pop_r, 1));
    Rect inner = rect_pad(pop_r, pad);
    Rect hdr_r = rect_cut_top(&inner, hdr_h);
    char hdr_buf[KBA_HDR_CAP];
    Str hdr_fit = ui_ellipsize_text(hdr_raw, OS_FONT_BOLD, f12,
                                    i32_max(1, hdr_r.w), hdr_buf, (isize)sizeof(hdr_buf));
    draw_text(c, OS_FONT_BOLD, f12, hdr_r.x,
              hdr_r.y + (hdr_r.h - fm12.line_height) / 2, hdr_fit, th->text);

    (void)rect_cut_top(&inner, gap);
    draw_rect_fill(c, rect_cut_top(&inner, 1), th->bar_border);
    (void)rect_cut_top(&inner, gap);

    if (st->capturing) {
        Rect cap_r = rect_cut_top(&inner, cap_h);
        Color cap_bg = rgba(th->accent_bg.r, th->accent_bg.g, th->accent_bg.b, KBA_CAP_BG_ALPHA);
        draw_rect_fill(c, cap_r, cap_bg);
        draw_rect_outline(c, cap_r, th->accent_bg, 1);
        Str cap_msg = STR("Press new shortcut\xE2\x80\xA6 (Esc to cancel)");
        char cap_buf[KBA_HDR_CAP];
        Str cap_fit = ui_ellipsize_text(cap_msg, OS_FONT_REGULAR, f11,
                                        i32_max(1, cap_r.w - pad * 2), cap_buf, (isize)sizeof(cap_buf));
        i32 tw = os_text_width(OS_FONT_REGULAR, f11, cap_fit);
        draw_text(c, OS_FONT_REGULAR, f11, cap_r.x + (cap_r.w - tw) / 2,
                  cap_r.y + (cap_r.h - fm11.line_height) / 2, cap_fit, th->text);

        (void)rect_cut_top(&inner, gap);
        Rect cancel_r = rect_cut_top(&inner, row_h);
        if (ui_button(&kbf, cancel_r, STR("Cancel"), f12, 1, 0, 0, 0).clicked) {
            st->capturing = 0;
            note_app_set_status(app, "Shortcut assignment cancelled");
            *ui->f.needs_redraw = 1;
        }
    } else {
        Rect assign_r = rect_cut_top(&inner, row_h);
        if (ui_button(&kbf, assign_r, STR("Assign Shortcut\xE2\x80\xA6"), f12, 1, 1, 1, 0).clicked) {
            st->capturing = 1;
            *ui->f.needs_redraw = 1;
        }
        if (has_override) {
            (void)rect_cut_top(&inner, gap);
            Rect rst_r = rect_cut_top(&inner, row_h);
            if (ui_button(&kbf, rst_r, STR("Reset to Default"), f12, 1, 0, 0, 0).clicked) {
                note_keybinds_reset(app, def->id);
                note_kba_persist_config(app);
                note_app_set_status_fmt(app, "Reset %s shortcut to default", def->label);
                note_kbd_assign_close(app);
                *ui->f.needs_redraw = 1;
            }
        }
        if (is_bound) {
            (void)rect_cut_top(&inner, gap);
            Rect clr_r = rect_cut_top(&inner, row_h);
            if (ui_button(&kbf, clr_r, STR("Clear Shortcut"), f12, 1, 0, 0, 0).clicked) {
                note_keybinds_set(app, def->id, OS_KEY_NONE, 0u, 1);
                note_kba_persist_config(app);
                note_app_set_status_fmt(app, "Cleared shortcut for %s", def->label);
                note_kbd_assign_close(app);
                *ui->f.needs_redraw = 1;
            }
        }
    }

    canvas_pop_clip(c);
    note_surface_end(c);
    UI_VERIFY_LAYER(c, UI_LAYER_BG);
    app->fast_paint.valid = 0;
    app->pop_fast_paint.valid = 0;
}
