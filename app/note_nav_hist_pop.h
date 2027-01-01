#pragma once

/*
 * app/note_nav_hist_pop.h — Browser-Style Click-Hold & Right-Click History Dropdown.
 * Shows per-tab Back/Forward file & view history with automatic search box (>8 items),
 * drag-release navigation, keyboard navigation, and live WYSIWYG/syntax hover previews.
 * Included by app/note_popovers.c. Pure C11, zero libc, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NHP_SEARCH_THRESHOLD = 8,
    NHP_MAX_ENTRIES      = 64,
    NHP_W_DP             = 340,
    NHP_MIN_W            = 240,
    NHP_MAX_ROWS_VIS     = 11,
    NHP_ROW_H_DP         = 28,
    NHP_ROW_MIN_H        = 22,
    NHP_SB_W_DP          = 8,
    NHP_SB_MIN_W         = 6,
    NHP_FOOT_H_DP        = 20,
    NHP_FOOT_MIN_H       = 16,
    NHP_META_CAP         = 96,
    NHP_TITLE_CAP        = 128,
    NHP_SEARCH_H_DP      = 28,
    NHP_SEARCH_MIN_H     = 24,
    NHP_MIN_VIS_ROWS     = 3,
    NHP_WHEEL_ROWS       = 3,
};

static const f64 NHP_HOLD_OPEN_SEC = 0.35;

typedef struct {
    i32            dir;
    b32            opened_by_hold;
    b32            search_forced;
    u64            tab_uid;
    TextBox        search_box;
    ScrollState    scroll;
    Rect           pop_rect;
    i32            hover_row;
    i32            hover_hist_idx;
    f64            hover_since_sec;
    f64            preview_last_sec;
    b32            preview_shown;
    Rect           hover_rect;
    NoteRecentMeta disk_meta;
    f64            disk_meta_sec;
} NoteNavHistPopState;

static NoteNavHistPopState *nhp_ensure(NoteApp *app) {
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (!v3) return 0;
    if (!v3->nav_hist_pop) v3->nav_hist_pop = os_mem_calloc(1, sizeof(NoteNavHistPopState));
    return (NoteNavHistPopState *)v3->nav_hist_pop;
}

static const NoteNavHistPopState *nhp_get(const NoteApp *app) {
    const NoteAppV3State *v3 = note_app_v3_get(app);
    return v3 ? (const NoteNavHistPopState *)v3->nav_hist_pop : 0;
}

void note_nav_hist_pop_free(NoteApp *app) {
    NoteAppV3State *v3 = (app && app->v3_app) ? (NoteAppV3State *)app->v3_app : 0;
    if (!v3 || !v3->nav_hist_pop) return;
    os_mem_free(v3->nav_hist_pop);
    v3->nav_hist_pop = 0;
}

void note_nav_hist_pop_open(NoteApp *app, i32 dir, b32 from_hold) {
    if (!app || dir == 0) return;
    const NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff) return;
    i32 cur = IDX_NONE;
    i32 cnt = note_tab_hist_count(tab, &cur);
    i32 avail = (dir < 0) ? cur : (cnt - 1 - cur);
    if (avail <= 0) return;

    note_app_close_popover(app, 1);
    NoteNavHistPopState *st = nhp_ensure(app);
    if (!st) return;
    st->dir = (dir < 0) ? -1 : 1;
    st->opened_by_hold = from_hold ? 1 : 0;
    st->search_forced = 0;
    st->tab_uid = tab->tab_uid;
    textbox_clear(&st->search_box);
    mem_zero(&st->scroll, sizeof(st->scroll));
    st->hover_row = IDX_NONE;
    st->hover_hist_idx = IDX_NONE;
    st->hover_since_sec = 0.0;
    st->preview_shown = 0;
    st->hover_rect = rect_make(0, 0, 0, 0);
    app->popover = POP_NAV_HIST;
    app->pop_kbd_idx = 0;
    app->fast_paint.valid = 0;
}

static void note_nav_hist_pop_on_close(NoteApp *app) {
    NoteAppV3State *v3 = (app && app->v3_app) ? (NoteAppV3State *)app->v3_app : 0;
    if (!v3) return;
    v3->nav_hold_dir = 0;
    v3->nav_hold_since_sec = 0.0;
    v3->nav_hold_opened = 0;
    NoteNavHistPopState *st = (NoteNavHistPopState *)v3->nav_hist_pop;
    if (st) {
        st->opened_by_hold = 0;
        st->hover_row = IDX_NONE;
        st->hover_hist_idx = IDX_NONE;
        st->hover_since_sec = 0.0;
        st->preview_shown = 0;
    }
}

f64 note_nav_hist_next_due_sec(const NoteApp *app) {
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (!v3) return 0.0;
    f64 due = 0.0;
    if (v3->nav_hold_dir != 0 && !v3->nav_hold_opened && v3->nav_hold_since_sec > 0.0) {
        due = v3->nav_hold_since_sec + NHP_HOLD_OPEN_SEC;
    }
    const NoteNavHistPopState *st = (const NoteNavHistPopState *)v3->nav_hist_pop;
    if (app->popover == POP_NAV_HIST && st && !st->preview_shown &&
        st->hover_row >= 0 && st->hover_since_sec > 0.0) {
        f64 p_due = st->hover_since_sec + NPREV_RECENT_DWELL_SEC;
        if (due <= 0.0 || p_due < due) due = p_due;
    }
    return due;
}

static const NoteTab *nhp_find_open_tab(const NoteApp *app, const NoteTabHistItem *it) {
    if (!app || !app->tabs || !it || !it->uri[0]) return 0;
    for (i32 i = 0; i < app->tab_count; ++i) {
        const NoteTab *t = &app->tabs[i];
        if (t->is_diff) continue;
        if (it->is_virtual && t->is_virtual_doc && cstr_eq(t->virtual_uri, it->uri)) return t;
        if (!it->is_virtual && !t->is_virtual_doc && t->path[0] && cstr_eq(t->path, it->uri)) return t;
    }
    return 0;
}

static Str nhp_entry_title(const NoteApp *app, const NoteTabHistItem *it, char *buf, isize cap) {
    if (!it || !it->uri[0]) return STR("Untitled");
    const NoteTab *ot = nhp_find_open_tab(app, it);
    if (ot && ot->display_title[0]) {
        cstr_copy_cstr(buf, cap, ot->display_title);
        return str_from_cstr(buf);
    }
    if (it->is_virtual) {
        Str ht = STR_EMPTY;
        if (note_help_lookup_uri(str_from_cstr(it->uri), &ht, 0) && ht.len > 0) {
            cstr_copy(buf, cap, ht);
            return str_from_cstr(buf);
        }
        cstr_copy_cstr(buf, cap, it->uri);
        return str_from_cstr(buf);
    }
    Str base = note_prev_path_part(str_from_cstr(it->uri), 1);
    if (base.len > 0) {
        cstr_copy(buf, cap, base);
        return str_from_cstr(buf);
    }
    cstr_copy_cstr(buf, cap, it->uri);
    return str_from_cstr(buf);
}

static Str nhp_entry_meta(const NoteTabHistItem *it, char *buf, isize cap) {
    Str vlbl = it->has_view_id ? note_view_label_pub(it->view_id) : STR_EMPTY;
    if (it->is_virtual) {
        if (it->top_line > 0) cstr_fmt(buf, cap, "Help \xC2\xB7 L%lld", it->top_line + 1);
        else cstr_copy_cstr(buf, cap, "Help");
        return str_from_cstr(buf);
    }
    if (it->has_view_id && it->view_id == (u32)VIEW_VISUAL_PREVIEW && note_path_is_3d_model(it->uri)) {
        vlbl = STR("3D Preview");
    }
    if (vlbl.len > 0 && it->top_line > 0) {
        cstr_fmt(buf, cap, "%.*s \xC2\xB7 L%lld", (i32)vlbl.len, vlbl.cdata, it->top_line + 1);
    } else if (vlbl.len > 0) {
        cstr_copy(buf, cap, vlbl);
    } else if (it->top_line > 0) {
        cstr_fmt(buf, cap, "L%lld", it->top_line + 1);
    } else {
        buf[0] = 0;
    }
    return str_from_cstr(buf);
}

static i32 nhp_collect_indices(const NoteApp *app, const NoteTab *tab, const NoteNavHistPopState *st,
                               i32 *out_idx, i32 cap, i32 *out_total) {
    i32 cur = IDX_NONE;
    i32 cnt = note_tab_hist_count(tab, &cur);
    i32 total = (cur >= 0) ? ((st->dir < 0) ? cur : (cnt - 1 - cur)) : 0;
    if (out_total) *out_total = total;
    if (total <= 0) return 0;

    Str q = str_trim(textbox_str(&st->search_box));
    i32 n = 0;
    ArenaTemp sc = scratch_begin(0, 0);
    NoteTabHistItem *it = arena_push(sc.arena, NoteTabHistItem, 1);
    char *tbuf = arena_push_raw(sc.arena, char, NHP_TITLE_CAP);
    char *mbuf = arena_push_raw(sc.arena, char, NHP_META_CAP);

    i32 step = (st->dir < 0) ? -1 : 1;
    for (i32 hi = cur + step; hi >= 0 && hi < cnt && n < cap; hi += step) {
        if (!note_tab_hist_get(tab, hi, it)) continue;
        if (q.len > 0) {
            Str ttl = nhp_entry_title(app, it, tbuf, NHP_TITLE_CAP);
            Str met = nhp_entry_meta(it, mbuf, NHP_META_CAP);
            Str uri = str_from_cstr(it->uri);
            if (!str_contains_nocase(ttl, q) && !str_contains_nocase(uri, q) && !str_contains_nocase(met, q)) {
                continue;
            }
        }
        out_idx[n++] = hi;
    }
    scratch_end(sc);
    return n;
}

static b32 note_nav_hist_pop_handle_keys(NoteApp *app, const OS_Input *inp, b32 *out_redraw) {
    if (!app || app->popover != POP_NAV_HIST) return 0;
    NoteNavHistPopState *st = nhp_ensure(app);
    NoteTab *tab = note_app_active_tab(app);
    if (!st || !tab || tab->is_diff) {
        note_app_close_popover(app, 0);
        *out_redraw = 1;
        return 1;
    }

    i32 idx_list[NHP_MAX_ENTRIES];
    i32 total = 0;
    i32 n = nhp_collect_indices(app, tab, st, idx_list, NHP_MAX_ENTRIES, &total);
    b32 show_search = (total > NHP_SEARCH_THRESHOLD || st->search_forced || st->search_box.len > 0) ? 1 : 0;

    for (i32 ki = 0; ki < inp->key_count; ++ki) {
        OS_Key k = inp->keys[ki].key;
        if (k == OS_KEY_ESCAPE) {
            note_app_close_popover(app, 0);
            *out_redraw = 1;
            return 1;
        }
        if (k == OS_KEY_RETURN) {
            i32 pick = (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < n) ? app->pop_kbd_idx : 0;
            if (n > 0 && pick < n) {
                i32 target = idx_list[pick];
                note_app_close_popover(app, 0);
                (void)note_tab_hist_go_idx(app, tab, target);
            } else {
                note_app_close_popover(app, 0);
            }
            *out_redraw = 1;
            return 1;
        }
        i32 nav = note_pop_list_nav_key(app, k, n, &st->scroll, 1, NHP_MAX_ROWS_VIS, 0, out_redraw);
        if (nav == POP_NAV_MOVED) {
            if (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < n) {
                st->hover_row = app->pop_kbd_idx;
                st->hover_hist_idx = idx_list[app->pop_kbd_idx];
                st->hover_since_sec = app->last_time_sec;
            }
            *out_redraw = 1;
            return 1;
        }
    }

    if (inp->text_len > 0 && !show_search) {
        st->search_forced = 1;
        show_search = 1;
    }
    if (show_search && textbox_handle_input(&st->search_box, inp, &app->frame, 0)) {
        app->pop_kbd_idx = 0;
        st->scroll.cur_y = 0.0f;
        st->scroll.target_y = 0.0f;
        st->hover_row = IDX_NONE;
        st->hover_hist_idx = IDX_NONE;
        *out_redraw = 1;
    }
    return 1;
}

static NotePrevMode nhp_preview_mode(const NoteApp *app, const NoteTabHistItem *it,
                                     const NoteTab *open_tab, SynLang *out_lang) {
    SynLang flang = open_tab ? open_tab->lang : SYN_LANG_PLAIN;
    NotePrevMode pmode = open_tab
                             ? note_prev_resolve_tab_mode(open_tab)
                             : note_prev_resolve_file_mode(app, it->uri, &flang, 0);
    if (it->is_virtual) {
        flang = SYN_LANG_MARKDOWN;
        pmode = NPREV_MODE_PROSE_WY;
    } else if (it->has_view_id) {
        NoteViewId vid = (NoteViewId)it->view_id;
        if (vid == VIEW_RAW || vid == VIEW_HEX || vid == VIEW_JSON_TREE) pmode = NPREV_MODE_RAW;
        else if (vid == VIEW_MD_HYBRID || vid == VIEW_WORD) pmode = NPREV_MODE_PROSE_WY;
        else if (vid == VIEW_TABLE) pmode = NPREV_MODE_TABLE;
        else if (vid == VIEW_HTML_WYSIWYG) pmode = NPREV_MODE_HTML_WY;
    }
    if (out_lang) *out_lang = flang;
    return pmode;
}

static Str nhp_skip_lines(Str s, i64 lines) {
    isize p = 0;
    i64 skipped = 0;
    while (p < s.len && skipped < lines) {
        if (s.data[p] == '\n') skipped++;
        p++;
    }
    return (p < s.len) ? str_slice(s, p, s.len) : s;
}

static void note_draw_nav_hist_preview_card(NoteUi *ui, const NoteTab *tab, NoteNavHistPopState *st) {
    if (!ui || !ui->app || !ui->f.c || !ui->th || !tab || !st) return;
    if (st->hover_hist_idx < 0) return;

    NotePrevMetrics m = {0};
    if (!note_prev_prepare(ui, st->hover_since_sec, &st->preview_last_sec,
                           NPREV_RECENT_DWELL_SEC, NPREV_WARM_SEC, NPREV_MONO_FONT_DP, &m)) return;

    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    ArenaTemp sc = scratch_begin(0, 0);
    NoteTabHistItem *it = arena_push(sc.arena, NoteTabHistItem, 1);
    if (!note_tab_hist_get(tab, st->hover_hist_idx, it)) {
        scratch_end(sc);
        return;
    }

    const NoteTab *open_tab = nhp_find_open_tab(app, it);
    Str help_title = STR_EMPTY;
    Str help_body = STR_EMPTY;
    b32 has_help = it->is_virtual ? note_help_lookup_uri(str_from_cstr(it->uri), &help_title, &help_body) : 0;

    const NoteRecentMeta *meta = 0;
    if (!open_tab && !it->is_virtual && it->uri[0]) {
        f64 now = (app->last_time_sec > 0.0) ? app->last_time_sec : os_now_sec();
        if (!st->disk_meta.loaded || !cstr_eq(st->disk_meta.path, it->uri) ||
            (now - st->disk_meta_sec) >= NPREV_STAT_TTL_SEC) {
            i64 mt = os_fs_mtime_sec(it->uri);
            st->disk_meta_sec = now;
            if (!st->disk_meta.loaded || !cstr_eq(st->disk_meta.path, it->uri) || st->disk_meta.mtime_sec != mt) {
                note_prev_probe_file_meta(it->uri, mt, &st->disk_meta);
            }
        }
        meta = &st->disk_meta;
    }

    i32 prev_lines = NPREV_RECENT_MAX_LINES;
    Str parent_s = (!it->is_virtual && !it->is_scratch) ? note_prev_path_part(str_from_cstr(it->uri), 0) : STR_EMPTY;
    i32 want_h = m.pad * 2 + m.lh13 + m.row_gap + (parent_s.len > 0 ? (m.lh11 + m.row_gap) : 0) +
                 m.lh11 + m.row_gap * 2 + 1 + m.box_pad * 2 + prev_lines * m.mono_lh;
    i32 card_w = 0;
    i32 card_h = 0;
    note_prev_fit_card(ui, &m, NPREV_REC_W_DP, NPREV_REC_MIN_W, want_h, &card_w, &card_h);

    Rect pop = st->pop_rect;
    i32 right_x = pop.x + pop.w + m.gap;
    i32 right_sp = c->w - m.margin - right_x;
    i32 left_sp = pop.x - m.gap - m.margin;
    i32 card_x = m.margin;
    if (right_sp >= card_w) card_x = right_x;
    else if (left_sp >= card_w) card_x = pop.x - m.gap - card_w;
    else if (right_sp >= NPREV_SIDE_MIN_W && right_sp >= left_sp) {
        card_w = right_sp;
        card_x = right_x;
    } else if (left_sp >= NPREV_SIDE_MIN_W) {
        card_w = left_sp;
        card_x = pop.x - m.gap - card_w;
    }
    i32 card_y = (st->hover_rect.h > 0) ? (st->hover_rect.y - m.pad) : pop.y;
    Rect card_r = rect_clamp_in(rect_make(card_x, card_y, card_w, card_h), rect_make(0, 0, c->w, c->h), m.margin);

    char *tbuf = arena_push_raw(sc.arena, char, NHP_TITLE_CAP);
    char *mbuf = arena_push_raw(sc.arena, char, NHP_META_CAP);
    Str raw_title = nhp_entry_title(app, it, tbuf, NHP_TITLE_CAP);
    Str view_meta = nhp_entry_meta(it, mbuf, NHP_META_CAP);

    Rect body = note_prev_card_begin(c, th, STR("nav_hist_preview"), card_r, m.pad);
    note_prev_draw_text_row(c, &app->frame, rect_cut_top(&body, m.lh13), OS_FONT_BOLD, m.f13,
                            raw_title, NOTE_TITLE_CAP, th->text);
    if (parent_s.len > 0) {
        (void)rect_cut_top(&body, m.row_gap);
        note_prev_draw_text_row(c, &app->frame, rect_cut_top(&body, m.lh11), OS_FONT_REGULAR, m.f11,
                                parent_s, PATH_CAP, th->muted_text);
    }

    (void)rect_cut_top(&body, m.row_gap);
    Str meta_s = view_meta.len > 0 ? view_meta : STR("History entry");
    if (open_tab) {
        char sz_buf[NPREV_FMT_CAP];
        note_format_bytes_short(open_tab->doc.total_bytes, sz_buf, (isize)sizeof(sz_buf));
        meta_s = view_meta.len > 0
                     ? str_fmt(&app->frame, "%.*s \xC2\xB7 %s", (i32)view_meta.len, view_meta.cdata, sz_buf)
                     : str_fmt(&app->frame, "Open tab \xC2\xB7 %s", sz_buf);
    } else if (has_help) {
        meta_s = str_fmt(&app->frame, "Built-in Documentation \xC2\xB7 %s", it->uri);
    } else if (meta && !meta->missing) {
        char sz_buf[NPREV_FMT_CAP];
        note_format_bytes_short(meta->size_bytes, sz_buf, (isize)sizeof(sz_buf));
        meta_s = view_meta.len > 0
                     ? str_fmt(&app->frame, "%.*s \xC2\xB7 %s", (i32)view_meta.len, view_meta.cdata, sz_buf)
                     : str_fmt(&app->frame, "%s", sz_buf);
    } else if (!it->is_virtual) {
        meta_s = STR("File not found");
    }
    note_prev_draw_text_row(c, &app->frame, rect_cut_top(&body, m.lh11), OS_FONT_REGULAR, m.f11,
                            meta_s, NOTE_STATUS_CAP, th->muted_text);
    note_prev_draw_divider(c, th, &body, m.row_gap);

    if (body.h >= m.mono_lh + 2 && body.w > m.box_pad * 2) {
        draw_rect_fill(c, body, th->bg);
        draw_rect_outline(c, body, th->bar_border, 1);
        Rect inner = rect_pad(body, m.box_pad);
        canvas_push_clip(c, inner);
        SynLang flang = SYN_LANG_PLAIN;
        NotePrevMode pmode = nhp_preview_mode(app, it, open_tab, &flang);

        if (it->has_view_id && it->view_id == (u32)VIEW_VISUAL_PREVIEW && note_path_is_3d_model(it->uri)) {
            draw_text(c, OS_FONT_MONO, m.fmono, inner.x, inner.y, STR("[3D Model Preview]"), th->muted_text);
        } else if (open_tab && !open_tab->doc.is_binary && open_tab->doc.total_bytes > 0) {
            i64 st_ln = i64_clamp(0, it->top_line, i64_max(0, doc_total_lines(&open_tab->doc) - 1));
            if (pmode == NPREV_MODE_HTML_WY) {
                note_prev_draw_html_doc(app, c, th, &open_tab->doc, inner, m.fmono, m.mono_lh, NPREV_RECENT_MAX_LINES);
            } else if (pmode == NPREV_MODE_PROSE_WY) {
                note_prev_draw_prose_doc(app, c, th, &open_tab->doc, st_ln, inner, m.fmono, m.mono_lh, NPREV_RECENT_MAX_LINES);
            } else if (pmode == NPREV_MODE_TABLE) {
                note_prev_draw_table_doc(app, c, th, open_tab, st_ln, inner, m.fmono, m.mono_lh, NPREV_RECENT_MAX_LINES);
            } else {
                b32 do_syn = (app->syntax_highlight && flang != SYN_LANG_PLAIN) ? 1 : 0;
                SynSpan *spans = do_syn ? arena_push_raw(&app->frame, SynSpan, NPREV_SYN_SPAN_CAP) : 0;
                u8 *lbuf = arena_push_raw(&app->frame, u8, NPREV_TAB_LINE_READ_CAP);
                u8 *cbuf = arena_push_raw(&app->frame, u8, NPREV_TAB_CLEAN_CAP);
                i64 total_ln = doc_total_lines(&open_tab->doc);
                i32 y = inner.y;
                for (i32 li = 0; li < NPREV_RECENT_MAX_LINES && st_ln + li < total_ln && y + m.mono_lh <= inner.y + inner.h; ++li) {
                    i64 nread = doc_read_line(&open_tab->doc, st_ln + li, lbuf, NPREV_TAB_LINE_READ_CAP, 0, 0);
                    isize clen = note_prev_sanitize_line(cbuf, NPREV_TAB_CLEAN_CAP, str_make(lbuf, (isize)nread), NPREV_TAB_SPACES);
                    if (clen > 0) {
                        note_prev_draw_syn_line(c, th, str_make(cbuf, clen), flang, do_syn, inner.x, y,
                                                inner.x + inner.w, m.fmono, spans);
                    }
                    y += m.mono_lh;
                }
            }
        } else if (has_help && help_body.len > 0) {
            Str slice = (it->top_line > 0) ? nhp_skip_lines(help_body, it->top_line) : help_body;
            note_prev_draw_prose_str(c, th, slice, inner, m.fmono, m.mono_lh, NPREV_RECENT_MAX_LINES);
        } else if (meta && !meta->missing && !meta->is_binary && meta->preview[0]) {
            Str ps = str_from_cstr(meta->preview);
            if (pmode == NPREV_MODE_HTML_WY) {
                note_prev_draw_html_file(app, c, th, it->uri, ps, inner, m.fmono, m.mono_lh, NPREV_RECENT_MAX_LINES);
            } else if (pmode == NPREV_MODE_PROSE_WY) {
                note_prev_draw_prose_str(c, th, ps, inner, m.fmono, m.mono_lh, NPREV_RECENT_MAX_LINES);
            } else if (pmode == NPREV_MODE_TABLE) {
                note_prev_draw_table_str(app, c, th, ps, (flang == SYN_LANG_TSV) ? '\t' : ',',
                                         inner, m.fmono, m.mono_lh, NPREV_RECENT_MAX_LINES);
            } else {
                b32 do_syn = (app->syntax_highlight && flang != SYN_LANG_PLAIN) ? 1 : 0;
                SynSpan *spans = do_syn ? arena_push_raw(&app->frame, SynSpan, NPREV_SYN_SPAN_CAP) : 0;
                isize pos = 0;
                i32 y = inner.y;
                for (i32 li = 0; li < NPREV_RECENT_MAX_LINES && pos < ps.len && y + m.mono_lh <= inner.y + inner.h; ++li) {
                    isize ls = pos;
                    while (pos < ps.len && ps.data[pos] != '\n') pos++;
                    note_prev_draw_syn_line(c, th, str_slice(ps, ls, pos), flang, do_syn, inner.x, y,
                                            inner.x + inner.w, m.fmono, spans);
                    if (pos < ps.len && ps.data[pos] == '\n') pos++;
                    y += m.mono_lh;
                }
            }
        } else {
            Str msg = (open_tab && open_tab->doc.is_binary) ? STR("[Binary file]")
                    : ((!meta || meta->missing) ? STR("[File not found]")
                    : (meta->is_binary ? STR("[Binary file]") : STR("(Empty file)")));
            draw_text(c, OS_FONT_MONO, m.fmono, inner.x, inner.y, msg, th->muted_text);
        }
        canvas_pop_clip(c);
    }
    note_prev_card_end(c);
    scratch_end(sc);
}

static void note_draw_nav_hist_popover(NoteUi *ui) {
    NoteApp *app = ui->app;
    NoteTab *tab = note_app_active_tab(app);
    NoteNavHistPopState *st = nhp_ensure(app);
    if (!tab || tab->is_diff || !st || tab->tab_uid != st->tab_uid) {
        note_app_close_popover(app, 0);
        return;
    }

    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 pad = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 row_h = ui_sc(z, NHP_ROW_H_DP, NHP_ROW_MIN_H);
    i32 hdr_h = note_pop_hdr_height(z);

    i32 idx_list[NHP_MAX_ENTRIES];
    i32 total = 0;
    i32 n = nhp_collect_indices(app, tab, st, idx_list, NHP_MAX_ENTRIES, &total);
    if (total <= 0) {
        note_app_close_popover(app, 0);
        return;
    }

    b32 show_search = (total > NHP_SEARCH_THRESHOLD || st->search_forced || st->search_box.len > 0) ? 1 : 0;
    i32 search_h = show_search ? (ui_sc(z, NHP_SEARCH_H_DP, NHP_SEARCH_MIN_H) + pad) : 0;
    i32 vis_rows = i32_clamp(1, (n > 0) ? n : 1, NHP_MAX_ROWS_VIS);
    i32 foot_h = st->opened_by_hold ? ui_sc(z, NHP_FOOT_H_DP, NHP_FOOT_MIN_H) : 0;

    i32 avail_w = i32_max(NHP_MIN_W, c->w - POP_EDGE_PAD);
    i32 pw = note_pop_fit_dim(z, NHP_W_DP, NHP_MIN_W, avail_w);
    i32 want_h = 2 + hdr_h + 1 + pad * 2 + search_h + vis_rows * row_h + foot_h;
    i32 nav_bot = app->anchors.tabs_h + app->anchors.tool_h;
    i32 max_h = i32_max(row_h * NHP_MIN_VIS_ROWS + hdr_h, c->h - nav_bot - POP_EDGE_PAD);
    Rect anchor = (st->dir < 0) ? app->nav_back_btn : app->nav_fwd_btn;
    Rect pop_rect = note_pop_anchor_below(anchor, 0, pw, i32_min(want_h, max_h), nav_bot, c->w, c->h);
    st->pop_rect = pop_rect;

    b32 allow = !app->anchors.clicked_chrome_toggle;
    b32 in_pop = ui_region_contains(pop_rect, inp->mouse_x, inp->mouse_y);
    b32 in_btn = (anchor.w > 0 && ui_region_contains(anchor, inp->mouse_x, inp->mouse_y)) ? 1 : 0;
    if (allow && !in_pop && (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT])) {
        note_app_close_popover(app, 0);
        *ui->f.needs_redraw = 1;
        return;
    }

    UiFrame puf = ui->f;
    puf.allow_input = allow;

    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER);
    note_surface_begin(c, NOTE_WT_POPOVER, STR("nav_hist_pop"), pop_rect, UI_WF_NONE);
    draw_soft_shadow(c, pop_rect, POP_SHADOW_LAYERS, POP_SHADOW_ALPHA);
    draw_rect_fill(c, pop_rect, th->bar_bg);
    draw_rect_outline(c, pop_rect, th->bar_border, 1);

    Rect hdr_r = {0};
    Rect client = {0};
    if (!note_pop_clipped_hdr_begin(ui, &puf, pop_rect, z, &hdr_r, &client)) {
        note_surface_end(c);
        return;
    }
    Str title = (st->dir < 0)
                    ? str_fmt(&app->frame, "Back History (%d)", total)
                    : str_fmt(&app->frame, "Forward History (%d)", total);
    note_pop_hdr_title(app, c, th, hdr_r, z, f12, title);

    Rect body = rect_pad(client, pad);
    if (show_search) {
        Rect sr = rect_cut_top(&body, ui_sc(z, NHP_SEARCH_H_DP, NHP_SEARCH_MIN_H));
        (void)rect_cut_top(&body, pad);
        (void)ui_textbox(&puf, sr, &st->search_box, STR("Filter history\xE2\x80\xA6"), 1);
    }

    Rect foot_r = (foot_h > 0 && body.h > foot_h + row_h) ? rect_cut_bottom(&body, foot_h) : rect_make(0, 0, 0, 0);

    i32 sb_w = ui_sc(z, NHP_SB_W_DP, NHP_SB_MIN_W);
    i32 content_h = i32_max(row_h, n * row_h);
    Rect list_r = body;
    Rect sb_r = {0};
    if (content_h > list_r.h && list_r.w > sb_w + pad) {
        sb_r = rect_cut_right(&list_r, sb_w);
        (void)rect_cut_right(&list_r, 2);
    }
    if (allow && in_pop && inp->scroll_y != 0.0f) {
        st->scroll.target_y -= inp->scroll_y * (f32)(row_h * NHP_WHEEL_ROWS);
        *ui->f.needs_redraw = 1;
    }
    f32 max_off = (f32)i32_max(0, content_h - list_r.h);
    st->scroll.target_y = f32_clamp(0.0f, st->scroll.target_y, max_off);
    st->scroll.cur_y = st->scroll.target_y;
    if (sb_r.w > 0) ui_scrollbar(&puf, sb_r, content_h, list_r.h, &st->scroll);

    i32 chosen = IDX_NONE;
    i32 hovered_row = IDX_NONE;
    i32 hovered_hist = IDX_NONE;
    Rect hovered_rect = rect_make(0, 0, 0, 0);

    canvas_push_clip(c, list_r);
    if (n <= 0) {
        OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
        draw_text(c, OS_FONT_REGULAR, f12, list_r.x + pad, list_r.y + (row_h - fm12.line_height) / 2,
                  STR("No matching history entries"), th->muted_text);
    } else {
        ArenaTemp sc = scratch_begin(0, 0);
        NoteTabHistItem *it = arena_push(sc.arena, NoteTabHistItem, 1);
        char *tbuf = arena_push_raw(sc.arena, char, NHP_TITLE_CAP);
        char *mbuf = arena_push_raw(sc.arena, char, NHP_META_CAP);
        char *ebuf = arena_push_raw(sc.arena, char, NHP_TITLE_CAP);
        i32 scroll_px = (i32)st->scroll.cur_y;

        for (i32 i = 0; i < n; ++i) {
            i32 ry = list_r.y + i * row_h - scroll_px;
            if (ry + row_h <= list_r.y) continue;
            if (ry >= list_r.y + list_r.h) break;
            Rect rr = rect_make(list_r.x, ry, list_r.w, row_h);
            if (!note_tab_hist_get(tab, idx_list[i], it)) continue;

            Str raw_t = nhp_entry_title(app, it, tbuf, NHP_TITLE_CAP);
            Str meta_s = nhp_entry_meta(it, mbuf, NHP_META_CAP);
            i32 meta_w = (meta_s.len > 0) ? (os_text_width(OS_FONT_REGULAR, f11, meta_s) + pad * 2) : 0;
            Str fit_t = ui_ellipsize_text(raw_t, OS_FONT_REGULAR, f12,
                                          i32_max(1, rr.w - pad * 2 - meta_w), ebuf, NHP_TITLE_CAP);
            b32 is_sel = (i == app->pop_kbd_idx) ? 1 : 0;
            UiBtnResult rres = ui_list_row(&puf, rr, fit_t, meta_s, f12, is_sel, 1);
            b32 over = (allow && ui_region_contains(list_r, inp->mouse_x, inp->mouse_y) &&
                        ui_region_contains(rr, inp->mouse_x, inp->mouse_y)) ? 1 : 0;
            if (rres.hovered || over) {
                hovered_row = i;
                hovered_hist = idx_list[i];
                hovered_rect = rr;
                if (st->opened_by_hold) app->pop_kbd_idx = i;
            }
            if (rres.clicked) chosen = idx_list[i];
        }
        scratch_end(sc);
    }
    canvas_pop_clip(c);

    if (foot_r.h > 0) {
        OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
        draw_text(c, OS_FONT_REGULAR, f11, foot_r.x + 2, foot_r.y + (foot_r.h - fm11.line_height) / 2,
                  STR("Release on an item to jump"), th->muted_text);
    }

    canvas_pop_clip(c);
    note_surface_end(c);

    if (hovered_row != st->hover_row || hovered_hist != st->hover_hist_idx) {
        st->hover_row = hovered_row;
        st->hover_hist_idx = hovered_hist;
        st->hover_since_sec = (hovered_row >= 0) ? ui->now_sec : 0.0;
        st->preview_shown = 0;
    }
    st->hover_rect = hovered_rect;

    if (st->opened_by_hold && inp->btn_released[OS_MBTN_LEFT]) {
        st->opened_by_hold = 0;
        if (hovered_hist >= 0) {
            chosen = hovered_hist;
        } else if (!in_btn && !in_pop) {
            note_app_close_popover(app, 0);
            *ui->f.needs_redraw = 1;
            return;
        }
        *ui->f.needs_redraw = 1;
    }

    if (chosen >= 0) {
        note_app_close_popover(app, 0);
        (void)note_tab_hist_go_idx(app, tab, chosen);
        *ui->f.needs_redraw = 1;
        return;
    }

    if (hovered_hist >= 0) {
        if (st->hover_since_sec > 0.0 && (ui->now_sec - st->hover_since_sec) >= NPREV_RECENT_DWELL_SEC) {
            st->preview_shown = 1;
        }
        note_draw_nav_hist_preview_card(ui, tab, st);
    }
}
