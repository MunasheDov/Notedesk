#pragma once

/* app/note_status_bar.h — Bottom status bar rendering & pills (included by note_chrome.h). */

const NoteDoc *note_html_wy_active_doc(const NoteTab *tab);
i32            note_sqlite_pending_count(const NoteTab *tab);

static void chrome_status_pop_pill(NoteUi *ui, ChromeAnchors *ca, Rect *row, i32 gap_s, i32 f11,
                                   Str lbl, NotePopoverKind kind, Str tip, b32 emph, Rect *out_btn) {
    NoteApp *app = ui->app;
    i32 pw = os_text_width(OS_FONT_BOLD, f11, lbl) + NC_STAT_PILL_PAD;
    if (row->w > pw + NC_STAT_MIN_LEFT_W) {
        (void)rect_cut_right(row, gap_s);
        *out_btn = rect_cut_right(row, pw);
        b32 act = (app->popover == kind || emph) ? 1 : 0;
        UiBtnResult res = ui_button(&ui->f, *out_btn, lbl, f11, 1, act, 0, 1);
        if (emph && out_btn->w > 2) draw_rect_fill(ui->f.c, rect_get_bottom(*out_btn, 1), ui->th->accent_bg);
        if (res.clicked) chrome_toggle_pop(ui, ca, kind);
        if (res.hovered) chrome_set_tooltip(ui, ca, *out_btn, tip, 0);
    } else {
        *out_btn = rect_make(0, 0, 0, 0);
    }
}

enum { NC_STAT_SEP_ALPHA = 140, NC_STAT_SEP_PAD = 4 };

static void chrome_draw_status_sep(SwCanvas *c, const ThemePalette *th, Rect *row, i32 gap_s) {
    if (row->w <= NC_STAT_MIN_LEFT_W + gap_s) return;
    (void)rect_cut_right(row, gap_s / 2);
    Rect sr = rect_cut_right(row, 1);
    i32 sy = sr.y + NC_STAT_SEP_PAD;
    i32 sh = i32_max(1, sr.h - NC_STAT_SEP_PAD * 2);
    draw_rect_fill(c, rect_make(sr.x, sy, 1, sh), rgba(th->bar_border.r, th->bar_border.g, th->bar_border.b, NC_STAT_SEP_ALPHA));
    (void)rect_cut_right(row, gap_s / 2);
}

static b32 chrome_draw_status_action_pill(NoteUi *ui, ChromeAnchors *ca, Rect *row, i32 gap_s,
                                          i32 f11, i32 lh11, Str lbl, Color col, Str tip) {
    i32 pw = os_text_width(OS_FONT_BOLD, f11, lbl) + NC_STAT_PILL_PAD;
    if (row->w <= pw + NC_STAT_MIN_LEFT_W) return 0;
    (void)rect_cut_right(row, gap_s);
    Rect pr = rect_cut_right(row, pw);
    b32 hov = ui->f.allow_input && ui_region_contains(pr, ui->f.inp->mouse_x, ui->f.inp->mouse_y);
    draw_rect_fill(ui->f.c, pr, rgba(col.r, col.g, col.b, hov ? (NC_BADGE_BG_A * 2) : NC_BADGE_BG_A));
    draw_rect_outline(ui->f.c, pr, col, 1);
    draw_text(ui->f.c, OS_FONT_BOLD, f11, pr.x + NC_STAT_PILL_PAD / 2, pr.y + (pr.h - lh11) / 2, lbl, col);
    if (hov) {
        if (tip.len > 0) chrome_set_tooltip(ui, ca, pr, tip, 0);
        if (ui->f.inp->btn_pressed[OS_MBTN_LEFT]) return 1;
    }
    return 0;
}

static void chrome_draw_status_pill(SwCanvas *c, Rect *row, i32 gap_s, i32 f11, i32 lh11, Str lbl, Color col) {
    i32 pw = os_text_width(OS_FONT_BOLD, f11, lbl) + NC_STAT_PILL_PAD;
    if (row->w <= pw + NC_STAT_MIN_LEFT_W) return;
    (void)rect_cut_right(row, gap_s);
    Rect pr = rect_cut_right(row, pw);
    draw_rect_fill(c, pr, rgba(col.r, col.g, col.b, NC_BADGE_BG_A));
    draw_rect_outline(c, pr, col, 1);
    draw_text(c, OS_FONT_BOLD, f11, pr.x + NC_STAT_PILL_PAD / 2, pr.y + (pr.h - lh11) / 2, lbl, col);
}
static void chrome_draw_overlay_controls(NoteUi *ui, ChromeAnchors *ca, Rect *row,
                                         i32 gap_s, i32 f11, i32 lh11) {
    NoteApp *app = ui->app;
    ca->overlay_prev_btn = ca->overlay_next_btn = ca->overlay_clear_btn = rect_make(0, 0, 0, 0);
    if (app->overlay_count <= 0) return;

    i32 cur_idx = overlay_h_to_idx0(app->overlay_cur);
    i32 cur_n = (cur_idx >= 0 && cur_idx < app->overlay_count) ? (cur_idx + 1) : 0;
    Str lbl = note_tr_fmt2(app, I18N_KEY_STATUS_HINTS, str_fmt(&app->frame, "%d", cur_n), str_fmt(&app->frame, "%d", app->overlay_count));
    i32 nav_w = os_text_width(OS_FONT_BOLD, f11, STR(">")) + NC_STAT_PILL_PAD;
    i32 clr_w = i32_max(row->h, nav_w), lbl_w = os_text_width(OS_FONT_BOLD, f11, lbl) + gap_s;
    if (row->w <= lbl_w + nav_w * 2 + clr_w + gap_s + NC_STAT_MIN_LEFT_W) return;

    (void)rect_cut_right(row, gap_s);
    ca->overlay_clear_btn = rect_cut_right(row, clr_w);
    ca->overlay_next_btn = rect_cut_right(row, nav_w);
    ca->overlay_prev_btn = rect_cut_right(row, nav_w);
    Rect lr = rect_cut_right(row, lbl_w);

    draw_text(ui->f.c, OS_FONT_BOLD, f11, lr.x, lr.y + (lr.h - lh11) / 2, lbl, ui->th->text);
    UiBtnResult pr = ui_button(&ui->f, ca->overlay_prev_btn, STR("<"), f11, 1, 0, 0, 1);
    if (pr.clicked) {
        (void)note_overlays_step(app, -1);
        *ui->f.needs_redraw = 1;
    }
    if (pr.hovered) chrome_set_tooltip(ui, ca, ca->overlay_prev_btn, note_cmd_fmt_tip(app, note_tr_c(app, "Previous hint"), CMD_OVERLAY_PREV), 0);

    UiBtnResult nr = ui_button(&ui->f, ca->overlay_next_btn, STR(">"), f11, 1, 0, 0, 1);
    if (nr.clicked) {
        (void)note_overlays_step(app, 1);
        *ui->f.needs_redraw = 1;
    }
    if (nr.hovered) chrome_set_tooltip(ui, ca, ca->overlay_next_btn, note_cmd_fmt_tip(app, note_tr_c(app, "Next hint"), CMD_OVERLAY_NEXT), 0);

    UiBtnResult cr = ui_icon_button(&ui->f, ca->overlay_clear_btn, DRAW_ICON_CLOSE, 1, 0, 0, 1);
    if (cr.clicked) {
        note_overlays_clear(app);
        *ui->f.needs_redraw = 1;
    }
    if (cr.hovered) chrome_set_tooltip(ui, ca, ca->overlay_clear_btn, note_cmd_fmt_tip(app, note_tr_c(app, "Clear hints"), CMD_OVERLAY_CLEAR), 0);
}

enum {
    NC_WC_CMT_OPEN_LEN = 4,
    NC_WC_CMT_DASH_N   = 2,
};

void note_status_count_words_no_html_cmt(const NoteDoc *doc, i64 lo, i64 hi,
                                         i64 *out_chars, i64 *out_words, b32 *out_approx);
void note_status_count_words_no_html_cmt(const NoteDoc *doc, i64 lo, i64 hi,
                                         i64 *out_chars, i64 *out_words, b32 *out_approx) {
    static const u8 kCmtOpen[NC_WC_CMT_OPEN_LEN] = { '<', '!', '-', '-' };
    if (out_chars) *out_chars = 0;
    if (out_words) *out_words = 0;
    if (out_approx) *out_approx = 0;
    if (!doc || hi <= lo) return;

    lo = i64_clamp(0, lo, doc->total_bytes);
    hi = i64_clamp(lo, hi, doc->total_bytes);
    i64 span = hi - lo;
    if (span <= 0) return;
    if (span > (i64)NPOL_STATS_SCAN_CAP) {
        if (out_approx) *out_approx = 1;
        if (out_chars) *out_chars = span;
        return;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *buf = arena_push_raw(scratch.arena, u8, NPOL_STATS_CHUNK_SZ);
    i64 chars = 0, words = 0, cmt_chars = 0, cmt_words = 0;
    b32 in_word = 0, cmt_in_word = 0, in_cmt = 0;
    i32 open_m = 0, close_m = 0;
    i64 pos = lo;

    while (pos < hi) {
        i64 to_read = i64_min((i64)NPOL_STATS_CHUNK_SZ, hi - pos);
        i64 got = doc_read_bytes(doc, pos, buf, to_read);
        if (got <= 0) break;
        for (i64 i = 0; i < got; ++i) {
            u8 b = buf[i];
            if (in_cmt) {
                if ((b & (u8)UTF8_CONT_MASK) != (u8)UTF8_CONT_TAG) {
                    cmt_chars++;
                    b32 cw = note_polish_is_word_byte(b);
                    if (cw && !cmt_in_word) cmt_words++;
                    cmt_in_word = cw;
                }
                if (b == '-') {
                    if (close_m < NC_WC_CMT_DASH_N) close_m++;
                } else if (b == '>' && close_m == NC_WC_CMT_DASH_N) {
                    in_cmt = 0;
                    close_m = 0;
                    cmt_chars = 0;
                    cmt_words = 0;
                    cmt_in_word = 0;
                    in_word = 0;
                } else {
                    close_m = 0;
                }
                continue;
            }
            if (b == kCmtOpen[open_m]) {
                open_m++;
                if (open_m == NC_WC_CMT_OPEN_LEN) {
                    in_cmt = 1;
                    open_m = 0;
                    close_m = 0;
                    cmt_chars = NC_WC_CMT_OPEN_LEN;
                    cmt_words = 0;
                    cmt_in_word = 0;
                    in_word = 0;
                }
                continue;
            }
            if (open_m > 0) {
                chars += (i64)open_m;
                open_m = 0;
                in_word = 0;
                if (b == kCmtOpen[0]) {
                    open_m = 1;
                    continue;
                }
            }
            if ((b & (u8)UTF8_CONT_MASK) != (u8)UTF8_CONT_TAG) {
                chars++;
                b32 is_w = note_polish_is_word_byte(b);
                if (is_w && !in_word) words++;
                in_word = is_w;
            }
        }
        pos += got;
    }
    scratch_end(scratch);
    if (in_cmt) {
        chars += cmt_chars;
        words += cmt_words;
    } else if (open_m > 0) {
        chars += (i64)open_m;
    }
    if (out_chars) *out_chars = chars;
    if (out_words) *out_words = words;
}

static inline b32 chrome_tab_strips_html_cmt(const NoteTab *tab) {
    return (tab && (tab->word_mode || (tab->lang == SYN_LANG_MARKDOWN && tab->md_wysiwyg))) ? 1 : 0;
}

static void chrome_cached_doc_stats(const NoteTab *tab, i64 *out_chars, i64 *out_words, b32 *out_approx) {
    static u64 s_uid = 0, s_gen = 0;
    static i64 s_bytes = -1, s_chars = 0, s_words = 0;
    static b32 s_approx = 0, s_strip = 0;
    if (!tab) return;
    b32 strip = chrome_tab_strips_html_cmt(tab);
    if (!strip) {
        note_cached_doc_stats(tab, out_chars, out_words, out_approx);
        return;
    }
    if (s_uid != tab->tab_uid || s_gen != tab->doc.edit_gen || s_bytes != tab->doc.total_bytes || s_strip != strip) {
        note_status_count_words_no_html_cmt(&tab->doc, 0, tab->doc.total_bytes, &s_chars, &s_words, &s_approx);
        s_uid = tab->tab_uid;
        s_gen = tab->doc.edit_gen;
        s_bytes = tab->doc.total_bytes;
        s_strip = strip;
    }
    if (out_chars) *out_chars = s_chars;
    if (out_words) *out_words = s_words;
    if (out_approx) *out_approx = s_approx;
}

static Str chrome_cached_word_count_lbl(NoteApp *app, const NoteTab *tab) {
    enum { NC_WC_DEBOUNCE_BYTES = 4096 };
    static const f64 NC_WC_DEBOUNCE_SEC = 0.25;
    Arena *a = &app->frame;
    static u64 s_wc_uid = 0, s_wc_gen = 0;
    static i64 s_wc_bytes = -1, s_wc_words = 0;
    static b32 s_wc_approx = 0, s_wc_strip = 0;
    if (!tab || tab->is_diff || tab->doc.is_binary) return STR_EMPTY;
    b32 strip = chrome_tab_strips_html_cmt(tab);
    b32 same_tab = (s_wc_uid == tab->tab_uid) ? 1 : 0;
    b32 typing_busy = (same_tab && tab->doc.total_bytes > (i64)NC_WC_DEBOUNCE_BYTES &&
                       app->last_user_edit_sec > 0.0 && app->last_time_sec >= app->last_user_edit_sec &&
                       (app->last_time_sec - app->last_user_edit_sec) < NC_WC_DEBOUNCE_SEC) ? 1 : 0;
    if (!typing_busy && (!same_tab || s_wc_gen != tab->doc.edit_gen || s_wc_bytes != tab->doc.total_bytes || s_wc_strip != strip)) {
        chrome_cached_doc_stats(tab, 0, &s_wc_words, &s_wc_approx);
        s_wc_uid = tab->tab_uid;
        s_wc_gen = tab->doc.edit_gen;
        s_wc_bytes = tab->doc.total_bytes;
        s_wc_strip = strip;
    }
    if (s_wc_approx) {
        Str sz = note_fmt_bytes_compact(a, tab->doc.total_bytes);
        return str_fmt(a, "~%.*s", (i32)sz.len, sz.cdata);
    }
    Str ws = note_fmt_commas_i64(a, s_wc_words);
    return note_tr_plural_str(app, I18N_KEY_N_WORD_ONE, I18N_KEY_N_WORD_FEW, I18N_KEY_N_WORD_MANY, s_wc_words, ws);
}

static Str chrome_status_pos(NoteApp *app, const NoteTab *tab) {
    if (tab && tab->view_id == VIEW_HTML_WYSIWYG) {
        const NoteDoc *d = note_html_wy_active_doc(tab);
        i64 ln = d ? (doc_line_from_offset(d, d->cursor) + 1) : 1;
        i64 col = d ? (doc_col_from_offset(d, d->cursor) + 1) : 1;
        if (app->ui_lang_idx <= 0) return str_fmt(&app->frame, "Ln %lld, Col %lld", ln, col);
        return note_tr_fmt2(app, I18N_KEY_STATUS_LN_COL,
                            str_fmt(&app->frame, "%lld", ln),
                            str_fmt(&app->frame, "%lld", col));
    }
    if (app->ui_lang_idx <= 0) return note_format_status_pos(&app->frame, tab);
    if (syn_lang_is_table(tab->lang) && tab->md_wysiwyg && tab->table) {
        i64 r_cnt = i64_abs(tab->table->cur_row - tab->table->sel_anchor_row) + 1;
        i32 c_cnt = i32_abs(tab->table->cur_col - tab->table->sel_anchor_col) + 1;
        return (r_cnt > 1 || c_cnt > 1)
                   ? note_tr_fmt2(app, I18N_KEY_STATUS_TBL_SEL, str_fmt(&app->frame, "%lld", r_cnt), str_fmt(&app->frame, "%d", c_cnt))
                   : note_tr_fmt2(app, I18N_KEY_STATUS_ROW_COL, str_fmt(&app->frame, "%lld", tab->table->cur_row + 1), str_fmt(&app->frame, "%d", tab->table->cur_col + 1));
    }
    return note_tr_fmt2(app, I18N_KEY_STATUS_LN_COL,
                        str_fmt(&app->frame, "%lld", doc_line_from_offset(&tab->doc, tab->doc.cursor) + 1),
                        str_fmt(&app->frame, "%lld", doc_col_from_offset(&tab->doc, tab->doc.cursor) + 1));
}
static Str chrome_status_sel(NoteApp *app, NoteTab *tab) {
    static u64 s_suid = 0, s_sgen = 0;
    static i64 s_slo = -1, s_shi = -1, s_sch = 0, s_swd = 0;
    static b32 s_sap = 0;
    if (app->ui_lang_idx <= 0) return note_format_sel_status(&app->frame, tab);
    if (!tab || (syn_lang_is_table(tab->lang) && tab->md_wysiwyg && tab->table)) return STR_EMPTY;
    i64 lo = 0, hi = 0;
    if (!doc_sel_range(&tab->doc, &lo, &hi) || hi <= lo) return STR_EMPTY;
    if (s_suid != tab->tab_uid || s_sgen != tab->doc.edit_gen || s_slo != lo || s_shi != hi) {
        note_count_utf8_words_chars(&tab->doc, lo, hi, &s_sch, &s_swd, &s_sap);
        s_suid = tab->tab_uid;
        s_sgen = tab->doc.edit_gen;
        s_slo = lo;
        s_shi = hi;
    }
    if (s_sap) return note_tr_fmt1(app, I18N_KEY_STATUS_SEL_APPROX, note_fmt_bytes_compact(&app->frame, hi - lo));
    Str cs = note_tr_plural_str(app, I18N_KEY_N_CHAR_ONE, I18N_KEY_N_CHAR_FEW, I18N_KEY_N_CHAR_MANY, s_sch, note_fmt_commas_i64(&app->frame, s_sch));
    Str ws = note_tr_plural_str(app, I18N_KEY_N_WORD_ONE, I18N_KEY_N_WORD_FEW, I18N_KEY_N_WORD_MANY, s_swd, note_fmt_commas_i64(&app->frame, s_swd));
    return note_tr_fmt2(app, I18N_KEY_STATUS_SEL_CHARS_WORDS, cs, ws);
}
static Str chrome_doc_stats_tip(NoteApp *app, const NoteTab *tab) {
    if (app->ui_lang_idx <= 0 && !chrome_tab_strips_html_cmt(tab)) return note_format_doc_stats_tooltip(&app->frame, tab);
    i64 lines = doc_total_lines(&tab->doc), chars = 0, words = 0;
    b32 approx = 0;
    Str ls = note_tr_plural_str(app, I18N_KEY_N_LINE_ONE, I18N_KEY_N_LINE_FEW, I18N_KEY_N_LINE_MANY, lines, note_fmt_commas_i64(&app->frame, lines));
    chrome_cached_doc_stats(tab, &chars, &words, &approx);
    if (approx || tab->doc.is_binary) {
        Str sz = note_fmt_bytes_compact(&app->frame, tab->doc.total_bytes);
        return str_fmt(&app->frame, "%.*s \xC2\xB7 %.*s", (i32)ls.len, ls.cdata, (i32)sz.len, sz.cdata);
    }
    Str ws = note_tr_plural_str(app, I18N_KEY_N_WORD_ONE, I18N_KEY_N_WORD_FEW, I18N_KEY_N_WORD_MANY, words, note_fmt_commas_i64(&app->frame, words));
    Str cs = note_tr_plural_str(app, I18N_KEY_N_CHAR_ONE, I18N_KEY_N_CHAR_FEW, I18N_KEY_N_CHAR_MANY, chars, note_fmt_commas_i64(&app->frame, chars));
    return str_fmt(&app->frame, "%.*s \xC2\xB7 %.*s \xC2\xB7 %.*s", (i32)ls.len, ls.cdata, (i32)ws.len, ws.cdata, (i32)cs.len, cs.cdata);
}

static void draw_status_bar(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs), gap_s = ui_sc(z, (f32)NC_GAP_S, NC_GAP_XS), gap_m = ui_sc(z, (f32)NC_GAP_M, NC_GAP_S);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    Rect bar = rect_make(0, c->h - ca->status_h, c->w, ca->status_h);
    ca->status_rect = bar;
    note_surface_begin(c, NOTE_WT_STATUS_BAR, STR("status_bar"), bar, UI_WF_NONE);
    draw_rect_fill(c, bar, th->bar_bg);
    draw_rect_fill(c, rect_get_top(bar, 1), th->bar_border);
    Rect row = rect_pad_xy(bar, gap_m, 1);

    Str upd_lbl = (app->updater.stage == UPD_STAGE_AVAILABLE) ? note_tr_fmt1(app, I18N_KEY_UPD_AVAILABLE_BADGE, str_from_cstr(app->updater.available_version))
                : (app->updater.stage == UPD_STAGE_READY_RESTART) ? note_tr(app, STR("Restart to Update"))
                : str_fmt(&app->frame, "v%s", NOTE_VERSION_STR);
    b32 upd_hi = (app->updater.stage == UPD_STAGE_AVAILABLE || app->updater.stage == UPD_STAGE_READY_RESTART);
    ca->updater_btn = rect_cut_right(&row, os_text_width(OS_FONT_BOLD, f11, upd_lbl) + NC_STAT_PILL_PAD);
    UiBtnResult ures = ui_button(&ui->f, ca->updater_btn, upd_lbl, f11, 1, upd_hi || app->popover == POP_UPDATER, upd_hi, !upd_hi);
    if (ures.clicked) chrome_toggle_pop(ui, ca, POP_UPDATER);
    if (ures.hovered) chrome_set_tooltip(ui, ca, ca->updater_btn, note_tr(app, STR("Check for NoteDesk updates")), 0);

    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (v3) {
        v3->encoding_btn_rect = rect_make(0, 0, 0, 0);
        if (!note_console_is_open(app)) v3->console_rect = rect_make(0, 0, 0, 0);
        if (!app->show_outline) v3->outline_rect = rect_make(0, 0, 0, 0);
    }
    ca->enc_btn = ca->lang_btn = ca->indent_btn = ca->eol_btn = rect_make(0, 0, 0, 0);

    if (tab && !tab->is_diff) {
        note_tab_sync_view_id(tab);
        if (tab->view_id == VIEW_SQLITE) {
            if (tab->codec_id != CODEC_ID_RAW_TEXT) {
                const char *cn = note_codec_short_name(tab->codec_id);
                if (cn && cn[0]) chrome_draw_status_pill(c, &row, gap_s, f11, fm11.line_height, str_from_cstr(cn), th->accent_bg);
            }
            i32 sql_pend = note_sqlite_pending_count(tab);
            if (sql_pend > 0) {
                Str plbl = str_fmt(&app->frame, "Pending: %d", sql_pend);
                chrome_draw_status_pill(c, &row, gap_s, f11, fm11.line_height, plbl, chrome_warn_amber(th));
            }
            if (tab->missing_file) {
                if (chrome_draw_status_action_pill(ui, ca, &row, gap_s, f11, fm11.line_height,
                                                   note_tr(app, STR("Missing")), chrome_warn_amber(th),
                                                   STR("File missing on disk \xC2\xB7 Click to retry reload"))) {
                    (void)note_app_reload_active_tab(app);
                    *ui->f.needs_redraw = 1;
                }
            }
        } else if (tab->view_id == VIEW_BIN_INFO || tab->view_id == VIEW_HEX) {
            chrome_draw_status_sep(c, th, &row, gap_s);
            Str enc_lbl = tab->doc.is_binary ? note_tr(app, STR("Binary")) : doc_encoding_label(tab->doc.encoding);
            chrome_status_pop_pill(ui, ca, &row, gap_s, f11, enc_lbl, POP_ENCODING,
                                   note_tr(app, STR("Text Encoding (Reopen / Save with Encoding)")), 0, &ca->enc_btn);
            if (v3) v3->encoding_btn_rect = ca->enc_btn;
            chrome_draw_status_sep(c, th, &row, gap_s);
            note_draw_status_muted(c, th, &row, gap_s, f11, fm11.line_height, NC_STAT_PILL_PAD, NC_STAT_MIN_LEFT_W,
                                   note_fmt_bytes_compact(&app->frame, tab->doc.total_bytes));
            if (tab->codec_id != CODEC_ID_RAW_TEXT && tab->codec_id != CODEC_ID_BIN) {
                const char *cn = note_codec_short_name(tab->codec_id);
                if (cn && cn[0]) chrome_draw_status_pill(c, &row, gap_s, f11, fm11.line_height, str_from_cstr(cn), th->accent_bg);
            }
            if (tab->missing_file) {
                if (chrome_draw_status_action_pill(ui, ca, &row, gap_s, f11, fm11.line_height,
                                                   note_tr(app, STR("Missing")), chrome_warn_amber(th),
                                                   STR("File missing on disk \xC2\xB7 Click to retry reload"))) {
                    (void)note_app_reload_active_tab(app);
                    *ui->f.needs_redraw = 1;
                }
            }
        } else {
            chrome_draw_status_sep(c, th, &row, gap_s);
            Str enc_lbl = tab->doc.is_binary ? note_tr(app, STR("Binary")) : doc_encoding_label(tab->doc.encoding);
            chrome_status_pop_pill(ui, ca, &row, gap_s, f11, enc_lbl, POP_ENCODING,
                                   note_tr(app, STR("Text Encoding (Reopen / Save with Encoding)")), 0, &ca->enc_btn);
            if (v3) v3->encoding_btn_rect = ca->enc_btn;
            chrome_draw_status_sep(c, th, &row, gap_s);
            Str lang_lbl = (tab->lang == SYN_LANG_PLAIN) ? note_tr(app, syn_lang_label(tab->lang)) : syn_lang_label(tab->lang);
            Str lang_tip = tab->lang_manual ? note_tr_fmt1(app, I18N_KEY_TIP_LANG_MANUAL, lang_lbl)
                                            : note_tr(app, STR("Select Syntax Language"));
            chrome_status_pop_pill(ui, ca, &row, gap_s, f11, lang_lbl, POP_LANG, lang_tip, tab->lang_manual, &ca->lang_btn);
            chrome_draw_status_sep(c, th, &row, gap_s);
            Str ind_lbl = note_tr_fmt1(app, note_tab_effective_use_spaces(app, tab) ? I18N_KEY_STATUS_SPACES : I18N_KEY_STATUS_TABS,
                                       str_fmt(&app->frame, "%d", note_tab_effective_tab_width(app, tab)));
            chrome_status_pop_pill(ui, ca, &row, gap_s, f11, ind_lbl, POP_INDENT, note_tr(app, STR("Indentation Settings")), 0, &ca->indent_btn);
            chrome_draw_status_sep(c, th, &row, gap_s);
            chrome_status_pop_pill(ui, ca, &row, gap_s, f11, doc_eol_label(tab->doc.eol), POP_EOL, note_tr(app, STR("Convert line endings (LF / CRLF / CR)")), 0, &ca->eol_btn);

            chrome_draw_status_sep(c, th, &row, gap_s);
            Str pos_lbl = chrome_status_pos(app, tab);
            i32 pw = os_text_width(OS_FONT_BOLD, f11, pos_lbl) + NC_STAT_PILL_PAD;
            if (row.w > pw + NC_STAT_MIN_LEFT_W) {
                (void)rect_cut_right(&row, gap_s);
                Rect pr = rect_cut_right(&row, pw);
                UiBtnResult pres = ui_button(&ui->f, pr, pos_lbl, f11, 1, app->goto_open, 0, 1);
                if (pres.clicked) {
                    note_app_open_goto(app);
                    *ui->f.needs_redraw = 1;
                }
                if (pres.hovered) {
                    Str dtip = chrome_doc_stats_tip(app, tab);
                    Str full_tip = str_fmt(&app->frame, "%.*s \xC2\xB7 Click or Ctrl+G to Go to Line", (i32)dtip.len, dtip.cdata);
                    chrome_set_tooltip(ui, ca, pr, full_tip, 0);
                }
            }
            if ((app->show_word_count || tab->word_mode) && !tab->doc.is_binary) {
                Str wc_lbl = chrome_cached_word_count_lbl(app, tab);
                i32 ww = os_text_width(OS_FONT_BOLD, f11, wc_lbl) + NC_STAT_PILL_PAD;
                if (wc_lbl.len > 0 && row.w > ww + NC_STAT_MIN_LEFT_W) {
                    (void)rect_cut_right(&row, gap_s);
                    Rect wr = rect_cut_right(&row, ww);
                    UiBtnResult wres = ui_button(&ui->f, wr, wc_lbl, f11, 1, 0, 0, 1);
                    if (wres.clicked) {
                        Str stats = chrome_doc_stats_tip(app, tab);
                        note_app_set_status_fmt(app, "%.*s", (i32)stats.len, stats.cdata);
                        *ui->f.needs_redraw = 1;
                    }
                    if (wres.hovered) chrome_set_tooltip(ui, ca, wr, chrome_doc_stats_tip(app, tab), 0);
                }
            }
            note_draw_status_muted(c, th, &row, gap_s, f11, fm11.line_height, NC_STAT_PILL_PAD, NC_STAT_MIN_LEFT_W, chrome_status_sel(app, tab));
            if (tab->codec_id != CODEC_ID_RAW_TEXT) {
                const char *cn = note_codec_short_name(tab->codec_id);
                if (cn && cn[0]) chrome_draw_status_pill(c, &row, gap_s, f11, fm11.line_height, str_from_cstr(cn), th->accent_bg);
            }
            if (tab->missing_file) {
                if (chrome_draw_status_action_pill(ui, ca, &row, gap_s, f11, fm11.line_height,
                                                   note_tr(app, STR("Missing")), chrome_warn_amber(th),
                                                   STR("File missing on disk \xC2\xB7 Click to retry reload"))) {
                    (void)note_app_reload_active_tab(app);
                    *ui->f.needs_redraw = 1;
                }
            }
            if (tab->word_mode) chrome_draw_status_pill(c, &row, gap_s, f11, fm11.line_height, note_tr_ctx(app, STR("status"), STR("Word")), th->accent_bg);
            i32 mc_n = note_mc_count(tab);
            if (mc_n > 1) {
                if (chrome_draw_status_action_pill(ui, ca, &row, gap_s, f11, fm11.line_height,
                                                   note_tr_plural(app, I18N_KEY_N_CURSOR_ONE, I18N_KEY_N_CURSOR_FEW, I18N_KEY_N_CURSOR_MANY, mc_n),
                                                   th->accent_bg, STR("Click to collapse to single cursor"))) {
                    note_mc_clear(tab);
                    note_app_set_status(app, "Collapsed to single cursor");
                    *ui->f.needs_redraw = 1;
                }
            }
        }
    }
    if (app->split_active) {
        if (chrome_draw_status_action_pill(ui, ca, &row, gap_s, f11, fm11.line_height,
                                           note_tr(app, STR("Split")), th->accent_bg,
                                           STR("Click to toggle split view"))) {
            (void)note_cmd_exec(app, CMD_SPLIT_TOGGLE, ui->now_sec);
            *ui->f.needs_redraw = 1;
        }
    }
    if (app->macro_recording) {
        if (chrome_draw_status_action_pill(ui, ca, &row, gap_s, f11, fm11.line_height,
                                           note_tr(app, STR("REC")), th->danger_fg,
                                           STR("Macro recording \xC2\xB7 Click to stop"))) {
            note_macro_toggle_record(app);
            *ui->f.needs_redraw = 1;
        }
    }
    chrome_draw_overlay_controls(ui, ca, &row, gap_s, f11, fm11.line_height);

    Str left_s = note_format_status_left(app, tab, ui->now_sec);
    if (app->ui_lang_idx > 0 && tab && tab->is_scratch && (!app->status_msg[0] || (app->status_until_sec > 0.0 && ui->now_sec > app->status_until_sec))) {
        left_s = note_tr(app, left_s);
    }
    if (left_s.len > 0 && row.w > NC_GAP_L) {
        canvas_push_clip(c, row);
        draw_text(c, OS_FONT_REGULAR, f11, row.x, row.y + (row.h - fm11.line_height) / 2, left_s, th->muted_text);
        canvas_pop_clip(c);
    }
    note_surface_end(c);
    doc_begin_frame_budget(0);
}
