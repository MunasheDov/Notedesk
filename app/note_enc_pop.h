#pragma once

/*
 * app/note_enc_pop.h — POP_ENCODING Popover & Tab Reopen-with-Encoding Helper (Pure C11).
 * Included by app/note_popovers.c.
 */

enum {
    ENC_POP_SAVE_COUNT   = NOTE_ENC_COUNT,
    ENC_POP_REOPEN_COUNT = 4,
    ENC_POP_TOTAL_COUNT  = ENC_POP_SAVE_COUNT + ENC_POP_REOPEN_COUNT,
    ENC_POP_MIN_W        = 196,
    ENC_POP_SEC_H_MIN    = 16,
    ENC_POP_EXTRA_PAD    = 16,
    ENC_POP_MOD_MASK     = OS_MOD_SHIFT | OS_MOD_CTRL | OS_MOD_ALT,
};

static const f32 ENC_POP_W_DP     = 220.0f;
static const f32 ENC_POP_SEC_H_DP = 19.0f;

static const char *const kEncSaveLabels[ENC_POP_SAVE_COUNT] = {
    "UTF-8",
    "UTF-8 with BOM",
    "UTF-16 LE",
    "UTF-16 BE",
    "Windows-1252",
};

static const char *const kEncReopenLabels[ENC_POP_REOPEN_COUNT] = {
    "Reopen as UTF-8",
    "Reopen as UTF-16 LE",
    "Reopen as UTF-16 BE",
    "Reopen as Windows-1252",
};

static const NoteEncoding kEncReopenTargets[ENC_POP_REOPEN_COUNT] = {
    NOTE_ENC_UTF8,
    NOTE_ENC_UTF16_LE,
    NOTE_ENC_UTF16_BE,
    NOTE_ENC_WIN1252,
};

static b32 note_enc_tab_has_disk_file(const NoteTab *tab) {
    return (tab && !tab->is_scratch && !tab->is_diff &&
            !tab->is_virtual_doc && tab->path[0] != 0) ? 1 : 0;
}

b32 note_tab_reopen_with_encoding(NoteApp *app, NoteTab *tab, NoteEncoding enc) {
    if (!app || !tab || enc >= NOTE_ENC_COUNT) return 0;
    if (!note_enc_tab_has_disk_file(tab)) {
        note_app_set_status(app, "Cannot reopen unsaved scratch tab");
        return 0;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    NoteDoc *tmp = arena_new(scratch.arena, NoteDoc);
    doc_init(tmp);
    char err[NOTE_STATUS_CAP];
    err[0] = 0;
    if (!doc_open_file_with_encoding(tmp, tab->path, enc, 1, err, (isize)sizeof(err))) {
        doc_free(tmp);
        note_app_set_status_fmt(app, "Reopen failed: %s", err[0] ? err : tab->display_title);
        scratch_end(scratch);
        return 0;
    }

    NoteDocEditFn saved_on_edit = tab->doc.on_edit;
    NoteDocSwapFn saved_on_swap = tab->doc.on_swap;
    void *saved_ctx = tab->doc.on_edit_ctx;

    note_tab_free_bin_view(tab);
    note_tab_free_sqlite(tab);
    note_asset_store_free(&tab->assets);
    note_sheet_book_free(&tab->sheets);
    note_tab_free_diff_snaps(tab);
    note_tab_free_md_tbl_edit(tab);
    note_tab_free_syn_cache(tab);

    doc_free(&tab->doc);
    tab->doc = *tmp;
    tab->doc.is_binary = 0;
    tab->doc.on_edit = saved_on_edit;
    tab->doc.on_swap = saved_on_swap;
    tab->doc.on_edit_ctx = saved_ctx;

    tab->hex_mode = 0;
    tab->codec_id = CODEC_ID_RAW_TEXT;
    tab->codec_lossy_confirmed = 0;
    if (tab->view_id == VIEW_HEX || tab->view_id == VIEW_BIN_INFO || tab->view_id == VIEW_SQLITE) {
        tab->view_id = VIEW_RAW;
    }

    tab->doc.cursor = 0;
    tab->doc.sel_anchor = 0;
    tab->doc.has_sel = 0;
    tab->top_line = 0;
    tab->top_subrow = 0;
    tab->scroll_x = 0;
    tab->scroll_px_off = 0.0f;
    tab->scroll_rem_px = 0.0f;
    tab->scroll_vel_px = 0.0f;
    tab->max_scroll_valid = 0;
    tab->preferred_x_px = IDX_NONE;
    tab->sel_stat_gen = 0;
    tab->brk_cache_gen = 0;
    tab->disk_mtime_sec = os_fs_mtime_sec(tab->path);
    tab->disk_changed_warned = 0;
    tab->missing_file = 0;
    NoteTabV3Ext *ext = (NoteTabV3Ext *)tab->v3_ext;
    if (ext) {
        ext->disk_deleted = 0;
        ext->recovery_active = 0;
    }

    note_app_refresh_tab_meta(app, tab);
    note_tab_sync_view_id(tab);
    app->fast_paint.valid = 0;
    app->find_query_hash = 0;

    Str elbl = doc_encoding_label(enc);
    note_app_set_status_fmt(app, "Reopened %s as %.*s", tab->display_title, (i32)elbl.len, elbl.cdata);
    scratch_end(scratch);
    return 1;
}

static i32 note_enc_pop_row_count(const NoteApp *app) {
    const NoteTab *tab = (app && app->tabs && app->active_tab >= 0 && app->active_tab < app->tab_count)
                             ? &app->tabs[app->active_tab]
                             : 0;
    return note_enc_tab_has_disk_file(tab) ? ENC_POP_TOTAL_COUNT : ENC_POP_SAVE_COUNT;
}

static void note_enc_exec_action(NoteApp *app, i32 idx) {
    NoteTab *tab = note_app_active_tab(app);
    if (!app || !tab || idx < 0) return;
    if (idx < ENC_POP_SAVE_COUNT) {
        if (tab->doc.is_binary) {
            note_app_set_status(app, "Binary file — use Reopen with Encoding to open as text");
        } else {
            NoteEncoding enc = (NoteEncoding)idx;
            (void)doc_set_encoding(&tab->doc, enc);
            app->fast_paint.valid = 0;
            note_app_sync_window_title(app);
            Str elbl = doc_encoding_label(enc);
            note_app_set_status_fmt(app, "Encoding set to %.*s", (i32)elbl.len, elbl.cdata);
        }
        note_app_close_popover(app, 0);
        return;
    }
    i32 ri = idx - ENC_POP_SAVE_COUNT;
    if (ri >= 0 && ri < ENC_POP_REOPEN_COUNT && note_enc_tab_has_disk_file(tab)) {
        (void)note_tab_reopen_with_encoding(app, tab, kEncReopenTargets[ri]);
        note_app_close_popover(app, 0);
    }
}

static Rect note_enc_pop_calc_rect(const NoteApp *app, const ChromeAnchors *ca,
                                   i32 win_w, i32 win_h, f32 z) {
    if (!app || !ca) return rect_make(0, 0, 0, 0);
    const NoteTab *tab = (app->tabs && app->active_tab >= 0 && app->active_tab < app->tab_count)
                             ? &app->tabs[app->active_tab]
                             : 0;
    b32 has_disk = note_enc_tab_has_disk_file(tab);
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    i32 sec_h = ui_sc(z, ENC_POP_SEC_H_DP, ENC_POP_SEC_H_MIN);
    i32 chk_sz = ui_sc(z, CPOP_CHECK_DP, CPOP_CHECK_MIN);
    i32 tpad = ui_sc(z, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);

    i32 widest = os_text_width(OS_FONT_BOLD, f11, note_tr(app, STR("Save with Encoding"))) + tpad * 2;
    for (i32 i = 0; i < ENC_POP_SAVE_COUNT; ++i) {
        i32 tw = os_text_width(OS_FONT_BOLD, f12, note_tr_cstr(app, kEncSaveLabels[i])) +
                 chk_sz + tpad * 2 + ENC_POP_EXTRA_PAD;
        if (tw > widest) widest = tw;
    }
    if (has_disk) {
        i32 sh2 = os_text_width(OS_FONT_BOLD, f11, note_tr(app, STR("Reopen with Encoding"))) + tpad * 2;
        if (sh2 > widest) widest = sh2;
        for (i32 i = 0; i < ENC_POP_REOPEN_COUNT; ++i) {
            i32 tw = os_text_width(OS_FONT_BOLD, f12, note_tr_cstr(app, kEncReopenLabels[i])) +
                     tpad * 2 + ENC_POP_EXTRA_PAD;
            if (tw > widest) widest = tw;
        }
    }

    i32 base_w = ui_sc(z, ENC_POP_W_DP, ENC_POP_MIN_W);
    i32 avail_w = i32_max(ENC_POP_MIN_W, win_w - POP_EDGE_PAD);
    i32 pw = i32_min(i32_max(base_w, widest + pad * 2), avail_w);
    i32 ph = pad * 2 + sec_h + ENC_POP_SAVE_COUNT * row_h;
    if (has_disk) ph += CPOP_DIV_H + sec_h + ENC_POP_REOPEN_COUNT * row_h;
    return note_pop_anchor_above(ca->enc_btn, pw, ph, win_w, win_h, ca->status_h);
}

static void note_enc_draw_sec_hdr(SwCanvas *c, const ThemePalette *th, Rect *inner,
                                  i32 sec_h, i32 tpad, i32 f11, i32 lh11, Str lbl) {
    Rect hr = rect_cut_top(inner, sec_h);
    if (hr.h <= 0) return;
    draw_text(c, OS_FONT_BOLD, f11, hr.x + tpad, hr.y + (hr.h - lh11) / 2, lbl, th->muted_text);
}

static void note_draw_enc_popover(NoteUi *ui, UiFrame *puf, Rect pop_rect, b32 pop_allow_click) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    NoteTab *tab = note_app_active_tab(app);
    b32 has_disk = note_enc_tab_has_disk_file(tab);

    f32 z = puf->scale;
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_BOLD, f11);
    i32 pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    i32 sec_h = ui_sc(z, ENC_POP_SEC_H_DP, ENC_POP_SEC_H_MIN);
    i32 chk_sz = ui_sc(z, CPOP_CHECK_DP, CPOP_CHECK_MIN);
    i32 tpad = ui_sc(z, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);
    Rect inner = rect_pad(pop_rect, pad);
    i32 clicked = IDX_NONE;

    canvas_push_clip(c, inner);
    note_enc_draw_sec_hdr(c, th, &inner, sec_h, tpad, f11, fm11.line_height,
                          note_tr(app, STR("Save with Encoding")));
    for (i32 i = 0; i < ENC_POP_SAVE_COUNT; ++i) {
        Rect rr = rect_cut_top(&inner, row_h);
        if (rr.h <= 0) break;
        b32 is_cur = (tab && !tab->doc.is_binary && tab->doc.encoding == (NoteEncoding)i) ? 1 : 0;
        b32 is_sel = (app->pop_kbd_idx >= 0) ? (app->pop_kbd_idx == i) : is_cur;
        UiBtnResult rres = ui_list_row(puf, rr, note_tr_cstr(app, kEncSaveLabels[i]), STR_EMPTY,
                                       f12, is_sel, pop_allow_click);
        if (is_cur) {
            Rect ck_r = rect_make(rr.x + rr.w - tpad - chk_sz,
                                  rr.y + (rr.h - chk_sz) / 2, chk_sz, chk_sz);
            Color ck_col = (is_sel && !rres.hovered) ? th->accent_fg : th->text;
            draw_icon_aa(c, ck_r, DRAW_ICON_CHECK, ck_col);
        }
        if (rres.clicked) clicked = i;
    }

    if (has_disk) {
        note_pop_draw_divider(c, th, &inner);
        note_enc_draw_sec_hdr(c, th, &inner, sec_h, tpad, f11, fm11.line_height,
                              note_tr(app, STR("Reopen with Encoding")));
        for (i32 i = 0; i < ENC_POP_REOPEN_COUNT; ++i) {
            Rect rr = rect_cut_top(&inner, row_h);
            if (rr.h <= 0) break;
            i32 idx = ENC_POP_SAVE_COUNT + i;
            b32 is_sel = (app->pop_kbd_idx == idx) ? 1 : 0;
            UiBtnResult rres = ui_list_row(puf, rr, note_tr_cstr(app, kEncReopenLabels[i]), STR_EMPTY,
                                           f12, is_sel, pop_allow_click);
            if (rres.clicked) clicked = idx;
        }
    }
    canvas_pop_clip(c);

    if (clicked >= 0) {
        note_enc_exec_action(app, clicked);
        *ui->f.needs_redraw = 1;
    }
}

static b32 note_enc_pop_handle_keys(NoteApp *app, const OS_Input *inp, b32 *out_redraw) {
    if (!app || !inp || app->popover != POP_ENCODING) return 0;
    i32 count = note_enc_pop_row_count(app);
    b32 consumed = 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods & (u32)ENC_POP_MOD_MASK;
        if (k == OS_KEY_ESCAPE) {
            note_app_close_popover(app, 0);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        if (m != 0u || count <= 0) continue;
        if (k == OS_KEY_DOWN || k == OS_KEY_UP || k == OS_KEY_HOME || k == OS_KEY_END) {
            NoteTab *tab = note_app_active_tab(app);
            i32 cur = (app->pop_kbd_idx >= 0)
                          ? app->pop_kbd_idx
                          : ((tab && !tab->doc.is_binary) ? (i32)tab->doc.encoding : 0);
            if (k == OS_KEY_DOWN) app->pop_kbd_idx = (cur + 1) % count;
            else if (k == OS_KEY_UP) app->pop_kbd_idx = (cur + count - 1) % count;
            else if (k == OS_KEY_HOME) app->pop_kbd_idx = 0;
            else app->pop_kbd_idx = count - 1;
            if (out_redraw) *out_redraw = 1;
            consumed = 1;
        } else if (k == OS_KEY_RETURN) {
            NoteTab *tab = note_app_active_tab(app);
            i32 pick = (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < count)
                           ? app->pop_kbd_idx
                           : ((tab && !tab->doc.is_binary) ? (i32)tab->doc.encoding : 0);
            note_enc_exec_action(app, pick);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
    }
    return consumed;
}
