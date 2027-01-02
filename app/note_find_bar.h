#pragma once

/* app/note_find_bar.h — Inline Find, Replace & Go to Line bar (included by note_chrome.h). */

extern b32 doc_find_next_range_ex(const NoteDoc *d, Str query, i64 from_off, b32 case_sensitive,
                                  b32 whole_word, b32 backward, i64 range_lo, i64 range_hi,
                                  i64 *out_lo, i64 *out_hi);
extern b32 doc_replace_current_range_ex(NoteDoc *d, Str query, Str replacement, b32 case_sensitive,
                                        b32 whole_word, b32 preserve_case, i64 range_lo, i64 range_hi,
                                        f64 now_sec);
extern i32 doc_replace_all_range_ex(NoteDoc *d, Str query, Str replacement, b32 case_sensitive,
                                    b32 whole_word, b32 preserve_case, i64 range_lo, i64 range_hi,
                                    f64 now_sec);
extern b32 doc_find_next_regex_ex(const NoteDoc *d, Str pattern, i64 from_off, b32 case_sensitive,
                                  b32 whole_word, b32 backward, i64 range_lo, i64 range_hi,
                                  i64 *out_lo, i64 *out_hi, b32 *out_bad_regex,
                                  char *err_out, isize err_cap);
extern i32 doc_count_matches_regex_ex(const NoteDoc *d, Str pattern, b32 case_sensitive,
                                      b32 whole_word, i64 range_lo, i64 range_hi, i32 cap,
                                      b32 *out_bad_regex, char *err_out, isize err_cap);
extern b32 doc_replace_current_regex_ex(NoteDoc *d, Str pattern, Str replacement,
                                        b32 case_sensitive, b32 whole_word, b32 preserve_case,
                                        i64 range_lo, i64 range_hi, f64 now_sec,
                                        b32 *out_bad_regex, char *err_out, isize err_cap);
extern i32 doc_replace_all_regex_ex(NoteDoc *d, Str pattern, Str replacement,
                                    b32 case_sensitive, b32 whole_word, b32 preserve_case,
                                    i64 range_lo, i64 range_hi, f64 now_sec,
                                    b32 *out_bad_regex, char *err_out, isize err_cap);
static void note_mark_scratch_edited(NoteApp *app, NoteTab *tab, f64 now_sec);

enum {
    NFB_HIST_CAP      = 16,
    NFB_ROW_MAX_SPANS = 256,
    NFB_ORD_SCAN_MAX  = 2 * 1024 * 1024,
    NFB_CHUNK_BYTES   = 16384,
    NFB_MIN_HL_W      = 2,
};

typedef struct {
    char items[NFB_HIST_CAP][BASE_TEXTBOX_CAP];
    i32  count;
    i32  pos;
    char draft[BASE_TEXTBOX_CAP];
    b32  browsing;
} FindBarHist;

typedef struct {
    u64 tab_uid;
    u64 edit_gen;
    u64 query_hash;
    i64 sel_lo;
    i64 sel_hi;
    b32 has_sel;
    i32 ordinal;
} FindOrdCache;

static FindBarHist  g_nfb_find_hist;
static FindBarHist  g_nfb_repl_hist;
static FindOrdCache g_nfb_ord_cache;

/* ---- Viewport Regex Span Collector & Row Highlighter ---- */

static b32 nfb_regex_word_ok(Str line, isize m0, isize m1) {
    if (m1 <= m0) return 1;
    if (note_polish_is_word_byte(line.data[m0]) && m0 > 0 &&
        note_polish_is_word_byte(line.data[m0 - 1])) return 0;
    if (note_polish_is_word_byte(line.data[m1 - 1]) && m1 < line.len &&
        note_polish_is_word_byte(line.data[m1])) return 0;
    return 1;
}

static isize nfb_step_utf8(Str line, isize pos) {
    if (pos >= line.len) return line.len + 1;
    isize p = pos + 1;
    while (p < line.len && (line.data[p] & UTF8_CONT_MASK) == UTF8_CONT_TAG) p++;
    return p;
}

i32 note_find_regex_line_spans(const BaseRegex *re, Str line, b32 whole_word,
                               BaseRegexSpan *out_spans, i32 max_spans) {
    if (!re || !out_spans || max_spans <= 0) return 0;
    BaseRegexSpan caps[BASE_REGEX_MAX_CAPS];
    i32 count = 0;
    for (isize lp = 0; lp <= line.len && count < max_spans;) {
        if (!base_regex_find(re, line, lp, 1, 1, caps, 0)) break;
        isize m0 = caps[0].start;
        isize m1 = caps[0].end;
        if (m0 < 0 || m1 < m0 || m1 > line.len) break;
        if (!whole_word || nfb_regex_word_ok(line, m0, m1)) {
            if (m1 > m0) out_spans[count++] = caps[0];
            lp = (m1 > m0) ? m1 : nfb_step_utf8(line, m0);
        } else {
            lp = nfb_step_utf8(line, m0);
        }
    }
    return count;
}

static b32 editor_highlight_find_regex_on_row(SwCanvas *c, const ThemePalette *th, Str line,
                                              i32 seg_start, i32 seg_end, i64 line_doc_start,
                                              const BaseRegex *re, b32 whole_word,
                                              i64 sel_lo, i64 sel_hi, b32 has_sel,
                                              i32 base_x, i32 row_y, i32 lh, i32 fpx, i32 tab_w) {
    if (!re || seg_end <= seg_start) return 0;
    ArenaTemp scr = scratch_begin(0, 0);
    BaseRegexSpan *spans = arena_push_raw(scr.arena, BaseRegexSpan, NFB_ROW_MAX_SPANS);
    i32 n = spans ? note_find_regex_line_spans(re, line, whole_word, spans, NFB_ROW_MAX_SPANS) : 0;
    b32 hit = 0;
    i32 pen_byte = seg_start;
    i32 pen_26_6 = 0;
    for (i32 i = 0; i < n; ++i) {
        i32 m0 = (i32)spans[i].start;
        i32 m1 = (i32)spans[i].end;
        if (m1 <= seg_start) continue;
        if (m0 >= seg_end) break;
        i32 h0 = i32_max(m0, seg_start);
        i32 h1 = i32_min(m1, seg_end);
        if (h1 <= h0) continue;
        if (h0 > pen_byte) {
            pen_26_6 += note_measure_span_26_6(line, pen_byte, h0, pen_26_6, OS_FONT_MONO, fpx, tab_w);
            pen_byte = h0;
        }
        i32 x0 = base_x + ((pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT);
        pen_26_6 += note_measure_span_26_6(line, pen_byte, h1, pen_26_6, OS_FONT_MONO, fpx, tab_w);
        pen_byte = h1;
        i32 x1 = base_x + ((pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT);
        i64 doc_lo = line_doc_start + (i64)m0;
        i64 doc_hi = line_doc_start + (i64)m1;
        b32 is_cur = has_sel && doc_lo == sel_lo && doc_hi == sel_hi;
        draw_rect_fill(c, rect_make(x0, row_y, i32_max(NFB_MIN_HL_W, x1 - x0), lh),
                       is_cur ? th->find_cur_bg : th->find_match_bg);
        hit = 1;
    }
    scratch_end(scr);
    return hit;
}

/* ---- Find/Replace History Ring Buffer ---- */

static void nfb_hist_push(FindBarHist *h, Str s) {
    if (!h || !s.data || s.len <= 0) return;
    isize clen = isize_min(s.len, (isize)BASE_TEXTBOX_CAP - 1);
    Str cs = str_make(s.data, clen);
    for (i32 i = 0; i < h->count; ++i) {
        if (str_eq(str_from_cstr(h->items[i]), cs)) {
            for (i32 j = i; j + 1 < h->count; ++j) {
                mem_copy(h->items[j], h->items[j + 1], BASE_TEXTBOX_CAP);
            }
            h->count--;
            break;
        }
    }
    if (h->count >= NFB_HIST_CAP) {
        for (i32 j = 0; j + 1 < h->count; ++j) {
            mem_copy(h->items[j], h->items[j + 1], BASE_TEXTBOX_CAP);
        }
        h->count = NFB_HIST_CAP - 1;
    }
    (void)cstr_copy(h->items[h->count], BASE_TEXTBOX_CAP, cs);
    h->count++;
    h->pos = h->count;
    h->browsing = 0;
}

static b32 nfb_hist_step(FindBarHist *h, TextBox *tb, i32 dir) {
    if (!h || !tb || h->count <= 0) return 0;
    if (!h->browsing) {
        if (dir > 0) return 0;
        (void)cstr_copy(h->draft, BASE_TEXTBOX_CAP, textbox_str(tb));
        h->browsing = 1;
        h->pos = h->count - 1;
        textbox_set(tb, str_from_cstr(h->items[h->pos]));
        return 1;
    }
    i32 next = h->pos + dir;
    if (next < 0) return 0;
    if (next >= h->count) {
        h->browsing = 0;
        h->pos = h->count;
        textbox_set(tb, str_from_cstr(h->draft));
        return 1;
    }
    h->pos = next;
    textbox_set(tb, str_from_cstr(h->items[h->pos]));
    return 1;
}

/* ---- Scope, Cache & Error Helpers ---- */

static void chrome_find_reset_cache(NoteApp *app) {
    app->find_query_hash = 0;
    app->find_count_gen = 0;
    app->find_count_tab_uid = 0;
    app->find_count_capped = 0;
    app->find_regex_err = 0;
    app->find_wrap_locked = 0;
    app->find_wrap_lock_dir = 0;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (v3) v3->find_regex_err_msg[0] = 0;
    g_nfb_ord_cache.query_hash = 0;
}

static b32 chrome_find_get_scope(const NoteApp *app, const NoteTab *tab, i64 *out_lo, i64 *out_hi) {
    *out_lo = 0;
    *out_hi = IDX_NONE;
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (!v3 || !v3->find_in_sel || !tab || v3->find_sel_tab_uid != tab->tab_uid) return 0;
    i64 lo = i64_clamp(0, v3->find_sel_lo, tab->doc.total_bytes);
    i64 hi = i64_clamp(lo, v3->find_sel_hi, tab->doc.total_bytes);
    if (hi <= lo) return 0;
    *out_lo = lo;
    *out_hi = hi;
    return 1;
}

static void chrome_find_toggle_in_sel(NoteApp *app, const NoteTab *tab) {
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (!v3) return;
    if (v3->find_in_sel) {
        v3->find_in_sel = 0;
    } else {
        i64 lo = 0;
        i64 hi = 0;
        if (tab && doc_sel_range(&tab->doc, &lo, &hi) && hi > lo) {
            v3->find_in_sel = 1;
            v3->find_sel_lo = lo;
            v3->find_sel_hi = hi;
            v3->find_sel_tab_uid = tab->tab_uid;
        } else {
            v3->find_in_sel = 0;
            note_app_set_status(app, note_tr_c(app, "Select text first to search in selection"));
        }
    }
    chrome_find_reset_cache(app);
}

static void chrome_find_set_regex_err_status(NoteApp *app) {
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (v3 && v3->find_regex_err_msg[0]) {
        note_app_set_status_fmt(app, "%s: %s", note_tr_c(app, "Bad regex"), v3->find_regex_err_msg);
    } else {
        note_app_set_status(app, note_tr_c(app, "Invalid regular expression"));
    }
}

/* ---- Find Navigation & Replace Actions ---- */

static void chrome_find_step_ex(NoteApp *app, NoteTab *tab, b32 backward, b32 is_repeat) {
    if (!app || !tab || tab->is_diff || app->find_box.len <= 0) return;
    Str q = textbox_str(&app->find_box);
    nfb_hist_push(&g_nfb_find_hist, q);
    i64 sel_lo = tab->doc.cursor;
    i64 sel_hi = tab->doc.cursor;
    (void)doc_sel_range(&tab->doc, &sel_lo, &sel_hi);
    i64 scope_lo = 0;
    i64 scope_hi = IDX_NONE;
    b32 in_sel = chrome_find_get_scope(app, tab, &scope_lo, &scope_hi);
    i64 start_from = backward ? sel_lo : sel_hi;
    if (in_sel && sel_lo == scope_lo && sel_hi == scope_hi) {
        start_from = backward ? scope_hi : scope_lo;
    }
    i64 lo = 0;
    i64 hi = 0;
    b32 bad = 0;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    char *err_buf = v3 ? v3->find_regex_err_msg : 0;
    isize err_cap = v3 ? (isize)ERR_CAP : 0;
    b32 found = app->find_regex
        ? doc_find_next_regex_ex(&tab->doc, q, start_from, app->find_case_sensitive,
                                 app->find_whole_word, backward, scope_lo, scope_hi,
                                 &lo, &hi, &bad, err_buf, err_cap)
        : doc_find_next_range_ex(&tab->doc, q, start_from, app->find_case_sensitive,
                                 app->find_whole_word, backward, scope_lo, scope_hi, &lo, &hi);
    app->find_regex_err = app->find_regex ? bad : 0;
    if (!found) {
        app->find_wrap_locked = 0;
        app->find_wrap_lock_dir = 0;
        if (bad) chrome_find_set_regex_err_status(app);
        else note_app_set_status(app, note_tr_c(app, "No matches found"));
        return;
    }
    b32 wrapped = backward ? (lo >= start_from) : (lo < start_from);
    if (is_repeat && wrapped) {
        app->find_wrap_locked = 1;
        app->find_wrap_lock_dir = backward ? -1 : 1;
        note_app_set_status(app, note_tr_c(app, backward ? "Start of file \xE2\x80\x94 press again to wrap"
                                                         : "End of file \xE2\x80\x94 press again to wrap"));
        return;
    }
    app->find_wrap_locked = 0;
    app->find_wrap_lock_dir = 0;
    tab->doc.sel_anchor = lo;
    tab->doc.cursor = hi;
    tab->doc.has_sel = (hi != lo) ? 1 : 0;
    note_app_center_cursor(app, tab);
}

static void chrome_find_step(NoteApp *app, NoteTab *tab, b32 backward) {
    chrome_find_step_ex(app, tab, backward, 0);
}

static b32 chrome_find_replace_one(NoteApp *app, NoteTab *tab, f64 now_sec) {
    if (!app || !tab || tab->is_diff || app->find_box.len <= 0) return 0;
    Str fq = textbox_str(&app->find_box);
    Str rq = textbox_str(&app->replace_box);
    nfb_hist_push(&g_nfb_find_hist, fq);
    if (rq.len > 0) nfb_hist_push(&g_nfb_repl_hist, rq);
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    b32 pres_case = (v3 && v3->find_preserve_case) ? 1 : 0;
    i64 scope_lo = 0;
    i64 scope_hi = IDX_NONE;
    b32 in_sel = chrome_find_get_scope(app, tab, &scope_lo, &scope_hi);
    i64 prev_total = tab->doc.total_bytes;
    b32 bad = 0;
    char *err_buf = v3 ? v3->find_regex_err_msg : 0;
    isize err_cap = v3 ? (isize)ERR_CAP : 0;
    b32 ok = app->find_regex
        ? doc_replace_current_regex_ex(&tab->doc, fq, rq, app->find_case_sensitive,
                                       app->find_whole_word, pres_case, scope_lo, scope_hi,
                                       now_sec, &bad, err_buf, err_cap)
        : doc_replace_current_range_ex(&tab->doc, fq, rq, app->find_case_sensitive,
                                       app->find_whole_word, pres_case, scope_lo, scope_hi, now_sec);
    app->find_regex_err = app->find_regex ? bad : 0;
    if (ok) {
        if (in_sel && v3) {
            i64 delta = tab->doc.total_bytes - prev_total;
            v3->find_sel_hi = i64_clamp(v3->find_sel_lo, v3->find_sel_hi + delta, tab->doc.total_bytes);
        }
        note_mc_clear(tab);
        note_mark_scratch_edited(app, tab, now_sec);
        chrome_find_step(app, tab, 0);
        return 1;
    }
    if (bad) chrome_find_set_regex_err_status(app);
    return bad;
}

static i32 chrome_find_replace_all(NoteApp *app, NoteTab *tab, f64 now_sec) {
    if (!app || !tab || tab->is_diff || app->find_box.len <= 0) return 0;
    Str fq = textbox_str(&app->find_box);
    Str rq = textbox_str(&app->replace_box);
    nfb_hist_push(&g_nfb_find_hist, fq);
    if (rq.len > 0) nfb_hist_push(&g_nfb_repl_hist, rq);
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    b32 pres_case = (v3 && v3->find_preserve_case) ? 1 : 0;
    i64 scope_lo = 0;
    i64 scope_hi = IDX_NONE;
    b32 in_sel = chrome_find_get_scope(app, tab, &scope_lo, &scope_hi);
    i64 prev_total = tab->doc.total_bytes;
    b32 bad = 0;
    char *err_buf = v3 ? v3->find_regex_err_msg : 0;
    isize err_cap = v3 ? (isize)ERR_CAP : 0;
    i32 n = app->find_regex
        ? doc_replace_all_regex_ex(&tab->doc, fq, rq, app->find_case_sensitive,
                                   app->find_whole_word, pres_case, scope_lo, scope_hi,
                                   now_sec, &bad, err_buf, err_cap)
        : doc_replace_all_range_ex(&tab->doc, fq, rq, app->find_case_sensitive,
                                   app->find_whole_word, pres_case, scope_lo, scope_hi, now_sec);
    app->find_regex_err = app->find_regex ? bad : 0;
    if (bad) {
        chrome_find_set_regex_err_status(app);
        return 0;
    }
    if (n > 0) {
        if (in_sel && v3) {
            i64 delta = tab->doc.total_bytes - prev_total;
            v3->find_sel_hi = i64_clamp(v3->find_sel_lo, v3->find_sel_hi + delta, tab->doc.total_bytes);
        }
        note_mc_clear(tab);
        note_mark_scratch_edited(app, tab, now_sec);
    } else {
        note_app_refresh_tab_meta(app, tab);
    }
    Str rs = note_tr_plural(app, I18N_KEY_FIND_REPLACED_ONE, I18N_KEY_FIND_REPLACED_FEW,
                            I18N_KEY_FIND_REPLACED_MANY, n);
    note_app_set_status_fmt(app, "%.*s", (i32)rs.len, rs.cdata);
    return n;
}

/* ---- Find/Replace Keyboard Toggles & History ---- */

b32 note_find_bar_handle_keys(NoteApp *app, NoteTab *tab, const OS_Input *inp,
                              f64 now_sec, b32 *out_redraw) {
    if (!app || !inp || !app->find_open || app->goto_open || app->popover != POP_NONE) return 0;
    if (inp->ime_active || (app->focus != FOCUS_FIND && app->focus != FOCUS_REPLACE)) return 0;
    if (inp->text_len > 0) {
        if (app->focus == FOCUS_FIND) g_nfb_find_hist.browsing = 0;
        else g_nfb_repl_hist.browsing = 0;
    }
    b32 handled = 0;
    for (isize ki = 0; ki < inp->key_count; ++ki) {
        OS_Key k = inp->keys[ki].key;
        u32 m = inp->keys[ki].mods & (OS_MOD_CTRL | OS_MOD_SHIFT | OS_MOD_ALT);
        if (k == OS_KEY_BACKSPACE || k == OS_KEY_DELETE) {
            if (app->focus == FOCUS_FIND) g_nfb_find_hist.browsing = 0;
            else g_nfb_repl_hist.browsing = 0;
        }
        if (m == OS_MOD_ALT) {
            if (k == OS_KEY_C) {
                app->find_case_sensitive = !app->find_case_sensitive;
                chrome_find_reset_cache(app);
                handled = 1;
            } else if (k == OS_KEY_W) {
                app->find_whole_word = !app->find_whole_word;
                chrome_find_reset_cache(app);
                handled = 1;
            } else if (k == OS_KEY_R) {
                app->find_regex = !app->find_regex;
                chrome_find_reset_cache(app);
                handled = 1;
            } else if (k == OS_KEY_L) {
                chrome_find_toggle_in_sel(app, tab);
                handled = 1;
            } else if (k == OS_KEY_P) {
                NoteAppV3State *v3 = note_app_v3_ensure(app);
                if (v3) v3->find_preserve_case = !v3->find_preserve_case;
                handled = 1;
            }
        } else if (m == (OS_MOD_CTRL | OS_MOD_ALT) && k == OS_KEY_RETURN) {
            if (tab && app->find_box.len > 0) {
                (void)chrome_find_replace_all(app, tab, now_sec);
                handled = 1;
            }
        } else if (m == 0 && (k == OS_KEY_UP || k == OS_KEY_DOWN)) {
            i32 dir = (k == OS_KEY_UP) ? -1 : 1;
            if (app->focus == FOCUS_FIND) {
                if (nfb_hist_step(&g_nfb_find_hist, &app->find_box, dir)) {
                    chrome_find_reset_cache(app);
                    handled = 1;
                }
            } else if (app->focus == FOCUS_REPLACE) {
                if (nfb_hist_step(&g_nfb_repl_hist, &app->replace_box, dir)) handled = 1;
            }
        }
    }
    if (handled && out_redraw) *out_redraw = 1;
    return handled;
}

/* ---- Scoped Literal Counter & Match Ordinal ("3 / 42") ---- */

static b32 nfb_lit_match_at(const NoteDoc *d, const u8 *buf, i64 base, i64 idx,
                            Str q, b32 cs, b32 ww) {
    if (!naf_buf_match_at(buf + idx, q.data, q.len, cs)) return 0;
    if (!ww) return 1;
    i64 lo = base + idx;
    i64 hi = lo + (i64)q.len;
    if (note_polish_is_word_byte(q.data[0]) && lo > 0 &&
        note_polish_is_word_byte(doc_byte_at(d, lo - 1))) return 0;
    if (note_polish_is_word_byte(q.data[q.len - 1]) && hi < d->total_bytes &&
        note_polish_is_word_byte(doc_byte_at(d, hi))) return 0;
    return 1;
}

static i32 chrome_find_count_literal_range(const NoteDoc *d, Str q, b32 cs, b32 ww,
                                           i64 r_lo, i64 r_hi, i32 cap, b32 *out_capped) {
    if (out_capped) *out_capped = 0;
    if (!d || q.len <= 0 || (i64)q.len > r_hi - r_lo) return 0;
    ArenaTemp scr = scratch_begin(0, 0);
    i64 qlen = (i64)q.len;
    i64 ccap = i64_max((i64)NFB_CHUNK_BYTES, qlen * 2);
    u8 *buf = arena_push_raw(scr.arena, u8, (isize)ccap);
    i32 count = 0;
    i64 pos = r_lo;
    while (buf && pos + qlen <= r_hi && count < cap) {
        i64 got = doc_read_bytes(d, pos, buf, i64_min(ccap, r_hi - pos));
        if (got < qlen) break;
        i64 i = 0;
        while (i <= got - qlen && count < cap) {
            if (nfb_lit_match_at(d, buf, pos, i, q, cs, ww)) {
                count++;
                i += qlen;
            } else {
                i++;
            }
        }
        if (pos + got >= r_hi) break;
        pos = i64_max(pos + i, pos + got - (qlen - 1));
    }
    scratch_end(scr);
    if (out_capped && count >= cap) *out_capped = 1;
    return count;
}

static i32 chrome_find_match_ordinal(const NoteTab *tab, Str q, u64 qh, b32 cs, b32 ww,
                                     b32 regex, i64 scope_lo, i64 scope_hi) {
    if (!tab || q.len <= 0 || tab->doc.total_bytes > (i64)NFB_ORD_SCAN_MAX) return 0;
    i64 sel_lo = 0;
    i64 sel_hi = 0;
    b32 has_sel = doc_sel_range(&tab->doc, &sel_lo, &sel_hi);
    if (!has_sel || sel_hi < sel_lo) return 0;
    if (g_nfb_ord_cache.tab_uid == tab->tab_uid && g_nfb_ord_cache.edit_gen == tab->doc.edit_gen &&
        g_nfb_ord_cache.query_hash == qh && g_nfb_ord_cache.sel_lo == sel_lo &&
        g_nfb_ord_cache.sel_hi == sel_hi && g_nfb_ord_cache.has_sel == has_sel) {
        return g_nfb_ord_cache.ordinal;
    }

    i64 r_lo = (scope_hi < 0) ? 0 : i64_clamp(0, scope_lo, tab->doc.total_bytes);
    i64 r_hi = (scope_hi < 0) ? tab->doc.total_bytes : i64_clamp(r_lo, scope_hi, tab->doc.total_bytes);
    i32 ord = 0;
    if (sel_lo >= r_lo && sel_hi <= r_hi) {
        ArenaTemp scr = scratch_begin(0, 0);
        if (regex) {
            BaseRegex re;
            if (base_regex_compile(&re, q, !cs, 0, 0)) {
                u8 *lbuf = arena_push_raw(scr.arena, u8, NOTE_LINE_READ_CAP);
                BaseRegexSpan caps[BASE_REGEX_MAX_CAPS];
                i64 fln = doc_line_from_offset(&tab->doc, r_lo);
                i64 tln = doc_line_from_offset(&tab->doc, sel_lo);
                i32 seen = 0;
                for (i64 ln = fln; lbuf && ln <= tln && seen < NOTE_MAX_FIND_COUNT && ord == 0; ++ln) {
                    i64 lstart = 0;
                    i64 lfull = 0;
                    i64 lread = doc_read_line(&tab->doc, ln, lbuf, NOTE_LINE_READ_CAP, &lstart, &lfull);
                    isize r_s = (isize)i64_clamp(0, r_lo - lstart, lread + 1);
                    isize r_e = (isize)i64_clamp(0, r_hi - lstart, lread);
                    Str line = str_make(lbuf, (isize)lread);
                    for (isize lp = r_s; lp <= r_e && seen < NOTE_MAX_FIND_COUNT;) {
                        if (!base_regex_find(&re, line, lp, 1, lread == lfull, caps, 0)) break;
                        isize m0 = caps[0].start;
                        isize m1 = caps[0].end;
                        if (m0 > r_e) break;
                        if (m1 <= r_e && (!ww || nfb_regex_word_ok(line, m0, m1))) {
                            i64 mlo = lstart + m0;
                            i64 mhi = lstart + m1;
                            if (mlo > sel_lo) break;
                            seen++;
                            if (mlo == sel_lo && mhi == sel_hi) {
                                ord = seen;
                                break;
                            }
                            lp = (m1 > m0) ? m1 : nfb_step_utf8(line, m0);
                        } else {
                            lp = nfb_step_utf8(line, m0);
                        }
                    }
                }
                base_regex_free(&re);
            }
        } else if ((sel_hi - sel_lo) == (i64)q.len) {
            i64 qlen = (i64)q.len;
            i64 scan_hi = i64_min(r_hi, sel_hi);
            i64 ccap = i64_max((i64)NFB_CHUNK_BYTES, qlen * 2);
            u8 *buf = arena_push_raw(scr.arena, u8, (isize)ccap);
            i64 pos = r_lo;
            i32 seen = 0;
            while (buf && pos + qlen <= scan_hi && seen < NOTE_MAX_FIND_COUNT && ord == 0) {
                i64 got = doc_read_bytes(&tab->doc, pos, buf, i64_min(ccap, scan_hi - pos));
                if (got < qlen) break;
                i64 i = 0;
                while (i <= got - qlen && seen < NOTE_MAX_FIND_COUNT) {
                    if (nfb_lit_match_at(&tab->doc, buf, pos, i, q, cs, ww)) {
                        seen++;
                        if (pos + i == sel_lo) {
                            ord = seen;
                            break;
                        }
                        i += qlen;
                    } else {
                        i++;
                    }
                }
                if (pos + got >= scan_hi) break;
                pos = i64_max(pos + i, pos + got - (qlen - 1));
            }
        }
        scratch_end(scr);
    }
    g_nfb_ord_cache = (FindOrdCache){
        tab->tab_uid, tab->doc.edit_gen, qh, sel_lo, sel_hi, has_sel, ord,
    };
    return ord;
}

static void chrome_find_draw_match_badge(NoteUi *ui, ChromeAnchors *ca, NoteTab *tab, Rect *io_r1,
                                         i32 f12, i32 lh12, i32 gap_m) {
    (void)note_v3_draw_find_match_badge;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    if (!tab || app->find_box.len <= 0) {
        app->find_regex_err = 0;
        if (note_async_find_is_busy(app)) note_async_find_request(app, tab, STR_EMPTY, 0, 0, 0);
        return;
    }

    Str q = textbox_str(&app->find_box);
    i64 scope_lo = 0;
    i64 scope_hi = IDX_NONE;
    b32 in_sel = chrome_find_get_scope(app, tab, &scope_lo, &scope_hi);
    u64 qh = naf_query_hash(q, app->find_case_sensitive, app->find_whole_word, app->find_regex);
    if (in_sel) {
        i64 bnd[2] = { scope_lo, scope_hi };
        qh ^= hash64_bytes(bnd, (isize)sizeof(bnd));
    }

    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (app->find_count_gen != tab->doc.edit_gen || app->find_query_hash != qh ||
        app->find_count_tab_uid != tab->tab_uid) {
        if (!in_sel && tab->doc.total_bytes > (i64)NAF_LARGE_FILE_BYTES) {
            note_async_find_request(app, tab, q, app->find_case_sensitive,
                                    app->find_whole_word, app->find_regex);
        } else {
            b32 bad = 0;
            b32 capped = 0;
            if (app->find_regex) {
                char *err_buf = v3 ? v3->find_regex_err_msg : 0;
                isize err_cap = v3 ? (isize)ERR_CAP : 0;
                app->find_match_count = doc_count_matches_regex_ex(
                    &tab->doc, q, app->find_case_sensitive, app->find_whole_word,
                    scope_lo, scope_hi, NOTE_MAX_FIND_COUNT, &bad, err_buf, err_cap);
                capped = (!bad && app->find_match_count >= NOTE_MAX_FIND_COUNT) ? 1 : 0;
            } else if (in_sel) {
                app->find_match_count = chrome_find_count_literal_range(
                    &tab->doc, q, app->find_case_sensitive, app->find_whole_word,
                    scope_lo, scope_hi, NOTE_MAX_FIND_COUNT, &capped);
                if (v3) v3->find_regex_err_msg[0] = 0;
            } else {
                app->find_match_count = doc_count_matches_ex2(
                    &tab->doc, q, app->find_case_sensitive, app->find_whole_word,
                    NOTE_MAX_FIND_COUNT, &capped);
                if (v3) v3->find_regex_err_msg[0] = 0;
            }
            app->find_regex_err = app->find_regex ? bad : 0;
            app->find_count_gen = tab->doc.edit_gen;
            app->find_count_tab_uid = tab->tab_uid;
            app->find_query_hash = qh;
            app->find_count_capped = capped;
            if (bad) chrome_find_set_regex_err_status(app);
        }
    }

    b32 busy = (!in_sel && note_async_find_is_busy(app)) ? 1 : 0;
    b32 is_err = (!busy && app->find_regex_err) ? 1 : 0;
    i32 ord = (!busy && !is_err && app->find_match_count > 0)
        ? chrome_find_match_ordinal(tab, q, qh, app->find_case_sensitive, app->find_whole_word,
                                    app->find_regex, scope_lo, scope_hi)
        : 0;

    Str cnt_s = STR_EMPTY;
    if (busy) {
        cnt_s = note_tr(app, STR("Searching\xE2\x80\xA6"));
    } else if (is_err) {
        cnt_s = note_tr(app, STR("Bad regex"));
    } else if (ord > 0) {
        cnt_s = app->find_count_capped
            ? str_fmt(&app->frame, "%d / %d+", ord, app->find_match_count)
            : str_fmt(&app->frame, "%d / %d", ord, app->find_match_count);
    } else if (app->find_count_capped) {
        cnt_s = note_tr_fmt1(app, I18N_KEY_FIND_MATCH_CAPPED,
                             str_fmt(&app->frame, "%d", app->find_match_count));
    } else {
        cnt_s = note_tr_plural(app, I18N_KEY_FIND_MATCH_ONE, I18N_KEY_FIND_MATCH_FEW,
                               I18N_KEY_FIND_MATCH_MANY, app->find_match_count);
    }
    i32 cw = os_text_width(is_err ? OS_FONT_BOLD : OS_FONT_REGULAR, f12, cnt_s);
    i32 need_w = is_err ? (cw + NC_STAT_PILL_PAD + gap_m) : (cw + gap_m * 2);
    if (io_r1->w < need_w) return;

    (void)rect_cut_left(io_r1, gap_m);
    if (is_err) {
        Rect br = rect_cut_left(io_r1, cw + NC_STAT_PILL_PAD);
        draw_rect_fill(c, br, rgba(th->danger_fg.r, th->danger_fg.g, th->danger_fg.b, NC_BADGE_BG_A));
        draw_rect_outline(c, br, th->danger_fg, 1);
        draw_text(c, OS_FONT_BOLD, f12, br.x + NC_STAT_PILL_PAD / 2,
                  br.y + (br.h - lh12) / 2, cnt_s, th->danger_fg);
        if (ui->f.allow_input && ui_region_contains(br, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) {
            Str tip = (v3 && v3->find_regex_err_msg[0])
                ? str_from_cstr(v3->find_regex_err_msg)
                : note_tr(app, STR("Invalid regular expression"));
            chrome_set_tooltip(ui, ca, br, tip, 1);
        }
    } else {
        Color tcol = (busy || app->find_match_count > 0) ? th->muted_text : th->danger_fg;
        draw_text(c, OS_FONT_REGULAR, f12, io_r1->x, io_r1->y + (io_r1->h - lh12) / 2, cnt_s, tcol);
    }
}

/* ---- Go to Line & Bar Widgets ---- */

static void chrome_goto_submit(NoteApp *app, NoteTab *tab) {
    if (!tab) return;
    Str s = str_trim(textbox_str(&app->goto_box));
    if (s.len <= 0) return;
    Cut parts = str_cut(s, ':');
    i64 line_no = 1;
    i64 col_no = 1;
    if (!str_parse_i64(str_trim(parts.head), &line_no)) return;
    if (parts.ok) (void)str_parse_i64(str_trim(parts.tail), &col_no);
    i64 tot = doc_total_lines(&tab->doc);
    i64 ls = 0;
    i64 le = 0;
    line_no = i64_clamp(1, line_no, i64_max(1, tot));
    doc_line_bounds(&tab->doc, line_no - 1, &ls, &le, 0);
    i64 off = ls;
    for (i64 c_i = 1; c_i < col_no && off < le; ++c_i) off = doc_step_right(&tab->doc, off);
    i64 prev_cur = tab->doc.cursor;
    i64 prev_top = tab->top_line;
    doc_move_cursor(&tab->doc, off, 0);
    note_app_center_cursor(app, tab);
    note_tab_hist_record_jump(tab, prev_cur, prev_top, tab->doc.cursor, tab->top_line);
    app->goto_open = 0;
    app->focus = FOCUS_EDITOR;
}

static void chrome_draw_clearable_box(NoteUi *ui, ChromeAnchors *ca, Rect slot, TextBox *tb,
                                      Str placeholder, NoteFocusKind focus_kind) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const UiStyle *st = ui->f.style;
    b32 focused = (app->focus == focus_kind) ? 1 : 0;
    Rect outer = slot;
    b32 has_pad = (outer.w > outer.h * 2) ? 1 : 0;
    Rect clr_slot = has_pad ? rect_cut_right(&slot, outer.h) : rect_make(0, 0, 0, 0);
    if (ui_textbox(&ui->f, slot, tb, placeholder, focused)) {
        ca->textbox_clicked = 1;
        app->focus = focus_kind;
        *ui->f.needs_redraw = 1;
    }
    if (has_pad) {
        Color bdr = focused ? st->active_border : st->input_border;
        draw_rect_fill(c, clr_slot, st->input_bg);
        draw_rect_fill(c, rect_make(slot.x + slot.w - 1, outer.y + 1, 1, i32_max(0, outer.h - 2)), st->input_bg);
        draw_rect_fill(c, rect_get_top(clr_slot, 1), bdr);
        draw_rect_fill(c, rect_get_bottom(clr_slot, 1), bdr);
        draw_rect_fill(c, rect_get_right(clr_slot, 1), bdr);
        Rect clr_r = rect_make(clr_slot.x, clr_slot.y + 1, i32_max(1, clr_slot.w - 1), i32_max(1, clr_slot.h - 2));
        if (tb->len > 0) {
            UiBtnResult cr = ui_icon_button(&ui->f, clr_r, DRAW_ICON_CLOSE, 1, 0, 0, 1);
            if (cr.clicked) {
                textbox_clear(tb);
                chrome_find_reset_cache(app);
                app->focus = focus_kind;
                ca->textbox_clicked = 1;
                *ui->f.needs_redraw = 1;
            }
            if (cr.hovered) chrome_set_tooltip(ui, ca, clr_r, note_tr(app, STR("Clear")), 1);
        } else if (ui->f.allow_input && ui_region_contains(clr_r, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) {
            if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_IBEAM;
            if (ui->f.inp->btn_pressed[OS_MBTN_LEFT]) {
                ca->textbox_clicked = 1;
                app->focus = focus_kind;
                *ui->f.needs_redraw = 1;
            }
        }
    }
}

static void chrome_find_toggle(NoteUi *ui, ChromeAnchors *ca, Rect *row, i32 gap_s,
                               i32 f12, Str lbl, Str tip, b32 *flag) {
    Rect r = rect_cut_left(row, chrome_btn_w(ui->f.scale, f12, lbl));
    UiBtnResult res = ui_button(&ui->f, r, lbl, f12, 1, *flag, 1, 0);
    if (res.clicked) {
        *flag = !*flag;
        chrome_find_reset_cache(ui->app);
        *ui->f.needs_redraw = 1;
    }
    if (res.hovered) chrome_set_tooltip(ui, ca, r, tip, 1);
    (void)rect_cut_left(row, gap_s);
}

static void draw_find_goto_bar(NoteUi *ui, NoteTab *tab, ChromeAnchors *ca) {
    NoteApp *app = ui->app;
    if (!app->find_open && !app->goto_open) return;
    if (ui->f.allow_input && app->find_open && !app->goto_open) {
        (void)note_find_bar_handle_keys(app, tab, ui->f.inp, ui->now_sec, ui->f.needs_redraw);
    }
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 gap_s = ui_sc(z, (f32)NC_GAP_S, NC_GAP_XS);
    i32 gap_m = ui_sc(z, (f32)NC_GAP_M, NC_GAP_S);
    i32 pad_y = gap_s;
    i32 row_h = ui_sc(z, app->tw.find_bar_h, NC_MIN_BTN_H + NC_GAP_M);

    Rect bar = rect_make(0, ca->tabs_h + ca->tool_h, c->w, ca->find_h);
    note_surface_begin(c, NOTE_WT_CHROME_BAR, STR("find_bar"), bar, UI_WF_NONE);
    draw_rect_fill(c, bar, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(bar, 1), th->bar_border);

    if (app->goto_open) {
        Rect row = rect_pad_xy(bar, gap_m, pad_y);
        Str lbl = note_tr(app, STR("Go to line:"));
        Str go_l = note_tr(app, STR("Go"));
        Rect lr = rect_cut_left(&row, os_text_width(OS_FONT_BOLD, f12, lbl));
        draw_text(c, OS_FONT_BOLD, f12, lr.x, lr.y + (lr.h - fm12.line_height) / 2, lbl, th->text);
        (void)rect_cut_left(&row, gap_m);
        i32 bw = i32_min(ui_sc(z, NC_GOTO_BOX_DP, NC_GOTO_BOX_MIN_W), i32_max(NC_GOTO_BOX_MIN_W, row.w / NC_BOX_W_DIV));
        if (ui_textbox(&ui->f, rect_cut_left(&row, bw), &app->goto_box, note_tr(app, STR("line or line:col")), app->focus == FOCUS_GOTO)) {
            ca->textbox_clicked = 1;
            app->focus = FOCUS_GOTO;
            *ui->f.needs_redraw = 1;
        }
        (void)rect_cut_left(&row, gap_s);
        if (ui_button(&ui->f, rect_cut_left(&row, chrome_btn_w(z, f12, go_l)), go_l, f12, 1, 1, 1, 0).clicked) {
            chrome_goto_submit(app, tab);
            *ui->f.needs_redraw = 1;
        }
        if (ui_icon_button(&ui->f, rect_cut_right(&row, row.h), DRAW_ICON_CLOSE, 1, 0, 0, 1).clicked) {
            app->goto_open = 0;
            app->focus = FOCUS_EDITOR;
            *ui->f.needs_redraw = 1;
        }
        note_surface_end(c);
        return;
    }

    NoteAppV3State *v3 = note_app_v3_ensure(app);
    b32 draw_replace = app->replace_open;
    Rect r1 = rect_pad_xy(rect_get_top(bar, row_h), gap_m, pad_y);
    Rect close_r = rect_cut_right(&r1, r1.h);
    (void)rect_cut_right(&r1, gap_s);
    i32 box_w = i32_min(ui_sc(z, NC_FIND_BOX_DP, NC_FIND_BOX_MIN_W), i32_max(NC_FIND_BOX_MIN_W, r1.w / NC_BOX_W_DIV));
    chrome_draw_clearable_box(ui, ca, rect_cut_left(&r1, box_w), &app->find_box, note_tr(app, STR("Find\xE2\x80\xA6")), FOCUS_FIND);
    (void)rect_cut_left(&r1, gap_s);
    chrome_find_toggle(ui, ca, &r1, gap_s, f12, STR("Aa"), note_tr(app, STR("Match Case")), &app->find_case_sensitive);
    chrome_find_toggle(ui, ca, &r1, gap_s, f12, STR("W"), note_tr(app, STR("Match Whole Word")), &app->find_whole_word);
    chrome_find_toggle(ui, ca, &r1, gap_s, f12, STR(".*"), note_tr(app, STR("Regular Expression")), &app->find_regex);
    if (v3) {
        Str sel_lbl = STR("Sel");
        Rect sel_r = rect_cut_left(&r1, chrome_btn_w(z, f12, sel_lbl));
        UiBtnResult sres = ui_button(&ui->f, sel_r, sel_lbl, f12, 1, v3->find_in_sel, 1, 0);
        if (sres.clicked) {
            chrome_find_toggle_in_sel(app, tab);
            *ui->f.needs_redraw = 1;
        }
        if (sres.hovered) chrome_set_tooltip(ui, ca, sel_r, note_tr(app, STR("Find in Selection (Alt+L)")), 1);
        (void)rect_cut_left(&r1, gap_s);
    }
    Str prev_l = note_tr(app, STR("Prev"));
    Str next_l = note_tr(app, STR("Next"));
    Str rep_l = note_tr(app, STR("Replace"));
    if (ui_button(&ui->f, rect_cut_left(&r1, chrome_btn_w(z, f12, prev_l)), prev_l, f12, app->find_box.len > 0, 0, 0, 0).clicked) {
        chrome_find_step(app, tab, 1);
        *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_left(&r1, gap_s);
    if (ui_button(&ui->f, rect_cut_left(&r1, chrome_btn_w(z, f12, next_l)), next_l, f12, app->find_box.len > 0, 0, 0, 0).clicked) {
        chrome_find_step(app, tab, 0);
        *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_left(&r1, gap_s);
    if (ui_button(&ui->f, rect_cut_left(&r1, chrome_btn_w(z, f12, rep_l)), rep_l, f12, 1, app->replace_open, 1, 0).clicked) {
        app->replace_open = !app->replace_open;
        if (app->replace_open) app->focus = FOCUS_REPLACE;
        *ui->f.needs_redraw = 1;
    }
    if (ui_icon_button(&ui->f, close_r, DRAW_ICON_CLOSE, 1, 0, 0, 1).clicked) {
        app->find_open = 0;
        app->replace_open = 0;
        app->find_wrap_locked = 0;
        app->find_wrap_lock_dir = 0;
        app->focus = FOCUS_EDITOR;
        *ui->f.needs_redraw = 1;
    }

    /* Match counter ("3 / 42"), Async Searching… or Bad regex badge with error tooltip */
    chrome_find_draw_match_badge(ui, ca, tab, &r1, f12, fm12.line_height, gap_m);

    /* Row 2: Replace controls */
    if (draw_replace) {
        Rect r2 = rect_pad_xy(rect_make(bar.x, bar.y + row_h, bar.w, row_h), gap_m, pad_y);
        Rect rbox_r = rect_cut_left(&r2, box_w);
        chrome_draw_clearable_box(ui, ca, rbox_r, &app->replace_box, note_tr(app, STR("Replace with\xE2\x80\xA6")), FOCUS_REPLACE);
        (void)rect_cut_left(&r2, gap_s);
        if (v3) {
            chrome_find_toggle(ui, ca, &r2, gap_s, f12, STR("AB"),
                               note_tr(app, STR("Preserve Case (Alt+P)")), &v3->find_preserve_case);
        }

        Rect one_r = rect_cut_left(&r2, chrome_btn_w(z, f12, rep_l));
        if (ui_button(&ui->f, one_r, rep_l, f12, tab && app->find_box.len > 0, 0, 0, 0).clicked && tab) {
            if (chrome_find_replace_one(app, tab, ui->now_sec)) *ui->f.needs_redraw = 1;
        }
        (void)rect_cut_left(&r2, gap_s);

        Str rep_all_l = note_tr(app, STR("Replace All"));
        Rect all_r = rect_cut_left(&r2, chrome_btn_w(z, f12, rep_all_l));
        if (ui_button(&ui->f, all_r, rep_all_l, f12, tab && app->find_box.len > 0, 0, 0, 0).clicked && tab) {
            (void)chrome_find_replace_all(app, tab, ui->now_sec);
            *ui->f.needs_redraw = 1;
        }
    }

    note_surface_end(c);
}
