#pragma once

/*
 * app/note_search_panel.h — Find in Open Tabs Bottom Dock Panel (Pure C11).
 *
 * Cross-tab literal & regex search dock (Ctrl+Shift+F) with cached scan results,
 * Aa / W / .* toggles synced with NoteApp find flags, highlighted match snippets,
 * and click-to-jump navigation across all open non-diff tabs.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, 0 verify-ui violations.
 */

#include "app/note_ui.h"
#include "app/note_proj_replace.h"
#include "base/base_regex.h"

enum {
    NSP_MAX_RESULTS     = 256,
    NSP_MAX_TAB_BYTES   = 2 * 1024 * 1024,
    NSP_CHUNK_BYTES     = 65536,
    NSP_SNIPPET_CAP     = 128,
    NSP_TITLE_BUF_CAP   = 128,
    NSP_SEL_PREFILL_MAX = 128,
    NSP_SNIP_LEAD_CTX   = 24,
    NSP_SNIP_WIN_TRIG   = 44,
    NSP_MIN_HDR_H       = 26,
    NSP_ROW_H_DP        = 24,
    NSP_ROW_H_MIN       = 18,
    NSP_BOX_W_DP        = 230,
    NSP_BOX_MIN_W       = 110,
    NSP_BOX_W_DIV       = 3,
    NSP_BTN_PAD_DP      = 12,
    NSP_BTN_PAD_MIN     = 8,
    NSP_GAP_S           = 4,
    NSP_GAP_XS          = 2,
    NSP_GAP_M           = 8,
    NSP_PAD_Y           = 4,
    NSP_VBAR_MIN_W      = 8,
    NSP_BADGE_MIN_W     = 64,
    NSP_TITLE_SHOW_MIN  = 520,
    NSP_FLAG_CASE       = 1u << 0,
    NSP_FLAG_WORD       = 1u << 1,
    NSP_FLAG_REGEX      = 1u << 2,
    NSP_LEN_SHIFT       = 32,
    NSP_HASH_MIX_A      = 0x9E3779B97F4A7C15ULL,
    NSP_HASH_MIX_B      = 0xBF58476D1CE4E5B9ULL,
    NSP_HEX_COLS        = 16,
    NSP_WHEEL_ROWS      = 3,
    NSP_PAGE_MIN_ROWS   = 4,
    NSP_SNIP_GAP_X      = 10,
    NSP_SNIP_GAP_MIN    = 6,
    NSP_LOC_MAX_DIV     = 3,
    NSP_LOC_MIN_W       = 60,
    NSP_ASCII_SPACE_LO  = 0x20,
    NSP_ASCII_DEL       = 0x7F,
    NSP_ELL_BYTES       = 3,
    NSP_HASH_SHL        = 6,
    NSP_HL_PAD_Y        = 2,
};

typedef struct {
    u64  tab_uid;
    i32  tab_idx;
    i64  line_idx;
    i64  match_lo;
    i64  match_hi;
    i32  snip_match_lo;
    i32  snip_match_hi;
    i32  snippet_len;
    char snippet[NSP_SNIPPET_CAP];
} NoteSearchHit;

typedef struct {
    u64           query_hash;
    u32           flags;
    u64           tabs_sig;
    i32           hit_count;
    i32           matched_tabs;
    i32           sel_idx;
    b32           truncated;
    b32           bad_regex;
    NoteSearchHit hits[NSP_MAX_RESULTS];
} NoteSearchCache;

static NoteSearchCache g_nsp_cache;

static inline b32 nsp_is_word_byte(u8 c) {
    return (ascii_is_alnum(c) || c == '_' || c > (u8)NSP_ASCII_DEL) ? 1 : 0;
}

static inline u64 nsp_mix_u64(u64 h, u64 v) {
    h ^= v + NSP_HASH_MIX_A + (h << NSP_HASH_SHL) + (h >> 2);
    return h;
}

static u64 nsp_compute_tabs_sig(const NoteApp *app) {
    u64 sig = nsp_mix_u64((u64)(uptr)app, (u64)app->tab_count);
    for (i32 i = 0; i < app->tab_count; ++i) {
        const NoteTab *t = &app->tabs[i];
        sig = nsp_mix_u64(sig, t->tab_uid);
        sig = nsp_mix_u64(sig, t->doc.edit_gen);
        sig = nsp_mix_u64(sig, (u64)t->doc.total_bytes);
        sig = nsp_mix_u64(sig, (u64)(t->is_diff ? 1 : 0) | ((u64)(t->doc.is_binary ? 1 : 0) << 1));
    }
    return sig;
}

static void nsp_build_snippet(Str line, isize rel_lo, isize rel_hi, NoteSearchHit *hit) {
    isize lead = 0;
    while (lead < line.len && (line.data[lead] == ' ' || line.data[lead] == '\t')) lead++;
    Str trimmed = str_slice(line, lead, line.len);
    isize m_lo = isize_clamp(0, rel_lo - lead, trimmed.len);
    isize m_hi = isize_clamp(m_lo, rel_hi - lead, trimmed.len);

    isize win_start = 0;
    b32 prefix_ell = 0;
    if (m_lo > NSP_SNIP_WIN_TRIG) {
        win_start = isize_max(0, m_lo - NSP_SNIP_LEAD_CTX);
        while (win_start < m_lo && (trimmed.data[win_start] & UTF8_CONT_MASK) == UTF8_CONT_TAG) {
            win_start++;
        }
        prefix_ell = (win_start > 0) ? 1 : 0;
    }

    i32 out_n = 0;
    if (prefix_ell && out_n + NSP_ELL_BYTES < NSP_SNIPPET_CAP) {
        Str ell = STR("\xE2\x80\xA6");
        mem_copy(hit->snippet + out_n, ell.data, (usize)ell.len);
        out_n += (i32)ell.len;
    }

    i32 snip_lo = out_n;
    i32 snip_hi = out_n;
    b32 set_lo = 0;
    b32 set_hi = 0;
    isize p = win_start;
    while (p < trimmed.len && out_n < NSP_SNIPPET_CAP - 1) {
        if (!set_lo && p >= m_lo) {
            snip_lo = out_n;
            set_lo = 1;
        }
        if (!set_hi && p >= m_hi) {
            snip_hi = out_n;
            set_hi = 1;
        }
        u8 b = trimmed.data[p];
        if (b < (u8)NSP_ASCII_SPACE_LO || b == (u8)NSP_ASCII_DEL) {
            hit->snippet[out_n++] = ' ';
            p++;
            continue;
        }
        if (b < UTF8_ASCII_LIMIT) {
            hit->snippet[out_n++] = (char)b;
            p++;
            continue;
        }
        const u8 *up = trimmed.data + p;
        const u8 *uend = trimmed.data + trimmed.len;
        (void)utf8_next(&up, uend);
        isize clen = (isize)(up - (trimmed.data + p));
        if (clen <= 0 || out_n + (i32)clen >= NSP_SNIPPET_CAP) break;
        mem_copy(hit->snippet + out_n, trimmed.data + p, (usize)clen);
        out_n += (i32)clen;
        p += clen;
    }
    if (!set_lo) snip_lo = out_n;
    if (!set_hi) snip_hi = out_n;
    hit->snippet[out_n] = 0;
    hit->snippet_len = out_n;
    hit->snip_match_lo = i32_clamp(0, snip_lo, out_n);
    hit->snip_match_hi = i32_clamp(hit->snip_match_lo, snip_hi, out_n);
}

static b32 nsp_lit_match_at(const u8 *buf, const u8 *pat, isize len, b32 cs) {
    if (cs) return mem_eq(buf, pat, (usize)len);
    for (isize i = 0; i < len; ++i) {
        if (ascii_lower(buf[i]) != ascii_lower(pat[i])) return 0;
    }
    return 1;
}

static b32 nsp_whole_word_ok(const NoteDoc *doc, i64 lo, i64 hi, Str match_sample) {
    if (match_sample.len <= 0) return 1;
    if (nsp_is_word_byte(match_sample.data[0]) && lo > 0) {
        if (nsp_is_word_byte(doc_byte_at(doc, lo - 1))) return 0;
    }
    if (nsp_is_word_byte(match_sample.data[match_sample.len - 1]) && hi < doc->total_bytes) {
        if (nsp_is_word_byte(doc_byte_at(doc, hi))) return 0;
    }
    return 1;
}

static void nsp_record_hit(NoteSearchCache *cache, const NoteTab *tab, i32 tab_idx,
                           i64 line_idx, i64 line_start, Str line_s, i64 m_lo, i64 m_hi,
                           b32 *tab_had_hit) {
    if (cache->hit_count >= NSP_MAX_RESULTS) {
        cache->truncated = 1;
        return;
    }
    NoteSearchHit *h = &cache->hits[cache->hit_count++];
    h->tab_uid = tab->tab_uid;
    h->tab_idx = tab_idx;
    h->line_idx = line_idx;
    h->match_lo = m_lo;
    h->match_hi = m_hi;
    nsp_build_snippet(line_s, (isize)(m_lo - line_start), (isize)(m_hi - line_start), h);
    if (!*tab_had_hit) {
        *tab_had_hit = 1;
        cache->matched_tabs++;
    }
}

static void nsp_scan_tab_literal(NoteSearchCache *cache, const NoteTab *tab, i32 tab_idx,
                                 Str query, b32 cs, b32 ww, u8 *chunk, u8 *lbuf) {
    i64 scan_lim = i64_min(tab->doc.total_bytes, (i64)NSP_MAX_TAB_BYTES);
    i64 qlen = (i64)query.len;
    if (qlen <= 0 || scan_lim < qlen) return;

    u8 first = cs ? query.data[0] : ascii_lower(query.data[0]);
    b32 tab_had = 0;
    i64 pos = 0;

    while (pos + qlen <= scan_lim && cache->hit_count < NSP_MAX_RESULTS) {
        i64 to_read = i64_min((i64)NSP_CHUNK_BYTES, scan_lim - pos);
        i64 got = doc_read_bytes(&tab->doc, pos, chunk, to_read);
        if (got < qlen) break;
        i64 lim = got - qlen;
        i64 i = 0;
        while (i <= lim) {
            u8 c0 = cs ? chunk[i] : ascii_lower(chunk[i]);
            if (c0 == first && nsp_lit_match_at(chunk + i, query.data, query.len, cs)) {
                i64 m_lo = pos + i;
                i64 m_hi = m_lo + qlen;
                if (!ww || nsp_whole_word_ok(&tab->doc, m_lo, m_hi, query)) {
                    if (cache->hit_count >= NSP_MAX_RESULTS) {
                        cache->truncated = 1;
                        return;
                    }
                    i64 ln = doc_line_from_offset(&tab->doc, m_lo);
                    i64 lstart = 0;
                    i64 lread = doc_read_line(&tab->doc, ln, lbuf, NOTE_LINE_READ_CAP, &lstart, 0);
                    nsp_record_hit(cache, tab, tab_idx, ln, lstart, str_make(lbuf, (isize)lread),
                                   m_lo, m_hi, &tab_had);
                    i += qlen;
                    continue;
                }
            }
            i++;
        }
        if (pos + got >= scan_lim) break;
        pos = i64_max(pos + i, pos + got - (qlen - 1));
    }
}

static void nsp_scan_tab_regex(NoteSearchCache *cache, const NoteTab *tab, i32 tab_idx,
                               const BaseRegex *re, b32 ww, u8 *chunk) {
    i64 scan_lim = i64_min(tab->doc.total_bytes, (i64)NSP_MAX_TAB_BYTES);
    if (scan_lim <= 0) return;

    b32 tab_had = 0;
    i64 pos = 0;
    i64 line_idx = 0;
    BaseRegexSpan caps[BASE_REGEX_MAX_CAPS];

    while (pos < scan_lim && cache->hit_count < NSP_MAX_RESULTS) {
        i64 to_read = i64_min((i64)NSP_CHUNK_BYTES, scan_lim - pos);
        i64 got = doc_read_bytes(&tab->doc, pos, chunk, to_read);
        if (got <= 0) break;

        /* Align chunk boundary to last newline so regex anchors never split a line */
        i64 use_len = got;
        if (pos + got < scan_lim) {
            i64 nl = got - 1;
            while (nl >= 0 && chunk[nl] != '\n') nl--;
            if (nl >= 0) use_len = nl + 1;
        }

        i64 off = 0;
        while (off < use_len && cache->hit_count < NSP_MAX_RESULTS) {
            i64 ls = off;
            while (off < use_len && chunk[off] != '\n') off++;
            i64 le = off;
            b32 has_nl = (off < use_len && chunk[off] == '\n') ? 1 : 0;
            if (has_nl) off++;
            if (le > ls && chunk[le - 1] == '\r') le--;

            Str line_s = str_make(chunk + ls, (isize)(le - ls));
            i64 doc_ls = pos + ls;
            isize lpos = 0;
            while (lpos <= line_s.len && cache->hit_count < NSP_MAX_RESULTS) {
                i32 ncaps = 0;
                if (!base_regex_find(re, line_s, lpos, 1, 1, caps, &ncaps)) break;
                isize m0 = caps[0].start;
                isize m1 = caps[0].end;
                if (m0 < 0 || m1 < m0 || m1 > line_s.len) break;
                Str m_str = str_slice(line_s, m0, m1);
                if (!ww || nsp_whole_word_ok(&tab->doc, doc_ls + (i64)m0, doc_ls + (i64)m1, m_str)) {
                    if (cache->hit_count >= NSP_MAX_RESULTS) {
                        cache->truncated = 1;
                        return;
                    }
                    nsp_record_hit(cache, tab, tab_idx, line_idx, doc_ls, line_s,
                                   doc_ls + (i64)m0, doc_ls + (i64)m1, &tab_had);
                }
                if (m1 > m0) {
                    lpos = m1;
                } else {
                    if (m0 >= line_s.len) break;
                    lpos = m0 + 1;
                }
            }
            if (has_nl) line_idx++;
        }
        pos += use_len;
    }
}

static void nsp_ensure_results(NoteApp *app) {
    NoteSearchCache *cache = &g_nsp_cache;
    Str query = textbox_str(&app->search_panel_box);
    u32 flags = (app->find_case_sensitive ? (u32)NSP_FLAG_CASE : 0u) |
                (app->find_whole_word ? (u32)NSP_FLAG_WORD : 0u) |
                (app->find_regex ? (u32)NSP_FLAG_REGEX : 0u);
    u64 qh = hash64_str(query) ^ ((u64)query.len << NSP_LEN_SHIFT);
    u64 tsig = nsp_compute_tabs_sig(app);

    if (cache->query_hash == qh && cache->flags == flags && cache->tabs_sig == tsig) {
        return;
    }
    static const f64 NSP_DEBOUNCE_SEC = 0.10;
    static f64 s_nsp_pend_sec = 0.0;
    static u64 s_nsp_pend_qh = 0;
    if (query.len > 0 && app->last_time_sec > 0.0 && cache->tabs_sig != 0) {
        if (s_nsp_pend_qh != qh) {
            s_nsp_pend_qh = qh;
            s_nsp_pend_sec = app->last_time_sec;
            app->animating = 1;
            return;
        }
        if ((app->last_time_sec - s_nsp_pend_sec) < NSP_DEBOUNCE_SEC) {
            app->animating = 1;
            return;
        }
    }
    s_nsp_pend_qh = qh;

    cache->query_hash = qh;
    cache->flags = flags;
    cache->tabs_sig = tsig;
    cache->hit_count = 0;
    cache->matched_tabs = 0;
    cache->truncated = 0;
    cache->bad_regex = 0;
    cache->sel_idx = 0;

    if (query.len <= 0 || !app->tabs || app->tab_count <= 0) {
        app->find_regex_err = 0;
        return;
    }

    BaseRegex re;
    mem_zero(&re, sizeof(re));
    if (app->find_regex) {
        char err[ERR_CAP];
        if (!base_regex_compile(&re, query, !app->find_case_sensitive, err, (isize)sizeof(err))) {
            cache->bad_regex = 1;
            app->find_regex_err = 1;
            return;
        }
    }
    app->find_regex_err = 0;

    ArenaTemp scr = scratch_begin(0, 0);
    u8 *chunk = arena_push_raw(scr.arena, u8, NSP_CHUNK_BYTES);
    u8 *lbuf = app->find_regex ? 0 : arena_push_raw(scr.arena, u8, NOTE_LINE_READ_CAP);

    if (chunk && (app->find_regex || lbuf)) {
        for (i32 ti = 0; ti < app->tab_count && cache->hit_count < NSP_MAX_RESULTS; ++ti) {
            const NoteTab *tab = &app->tabs[ti];
            if (tab->is_diff || tab->doc.is_binary || tab->doc.total_bytes <= 0) continue;
            if (app->find_regex) {
                nsp_scan_tab_regex(cache, tab, ti, &re, app->find_whole_word, chunk);
            } else {
                nsp_scan_tab_literal(cache, tab, ti, query, app->find_case_sensitive,
                                     app->find_whole_word, chunk, lbuf);
            }
        }
    }

    if (app->find_regex) base_regex_free(&re);
    scratch_end(scr);
}

static b32 nsp_jump_to_hit(NoteApp *app, const NoteSearchHit *hit) {
    if (!app || !hit || !app->tabs) return 0;
    i32 tidx = note_app_find_tab_by_uid(app, hit->tab_uid);
    if (tidx < 0 || tidx >= app->tab_count) return 0;
    NoteTab *tab = &app->tabs[tidx];
    if (tab->is_diff) return 0;

    app->active_tab = tidx;
    i64 lo = i64_clamp(0, hit->match_lo, tab->doc.total_bytes);
    i64 hi = i64_clamp(lo, hit->match_hi, tab->doc.total_bytes);
    doc_move_cursor(&tab->doc, lo, 0);
    if (hi > lo) doc_move_cursor(&tab->doc, hi, 1);
    tab->preferred_x_px = IDX_NONE;

    if (tab->hex_mode) {
        tab->hex_sel_off = i64_clamp(0, lo, i64_max(0, tab->doc.total_bytes - 1));
        tab->hex_scroll_row = tab->hex_sel_off / NSP_HEX_COLS;
    } else {
        note_app_center_cursor(app, tab);
    }

    app->focus = FOCUS_EDITOR;
    note_app_sync_window_title(app);
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
    return 1;
}

static inline i32 nsp_btn_w(f32 z, i32 fpx, Str lbl) {
    return os_text_width(OS_FONT_BOLD, fpx, lbl) + ui_sc(z, (f32)NSP_BTN_PAD_DP, NSP_BTN_PAD_MIN);
}

static void nsp_reset_scroll(NoteApp *app) {
    app->search_panel_scroll.cur_y = 0.0f;
    app->search_panel_scroll.target_y = 0.0f;
    app->search_panel_scroll.vel_y = 0.0f;
}

void note_search_panel_open(NoteApp *app) {
    if (!app) return;
    note_app_close_popover(app, 1);
    app->show_search_panel = 1;
    app->show_reveal_codes = 0;

    NoteTab *tab = note_app_active_tab(app);
    if (tab && !tab->is_diff && !tab->doc.is_binary) {
        i64 lo = 0;
        i64 hi = 0;
        if (doc_sel_range(&tab->doc, &lo, &hi) && hi - lo > 0 && hi - lo <= NSP_SEL_PREFILL_MAX) {
            u8 buf[NSP_SEL_PREFILL_MAX + 1];
            i64 n = doc_read_bytes(&tab->doc, lo, buf, hi - lo);
            b32 single_line = 1;
            for (i64 i = 0; i < n; ++i) {
                if (buf[i] == '\n' || buf[i] == '\r') single_line = 0;
            }
            if (single_line && n > 0) {
                textbox_set(&app->search_panel_box, str_make(buf, (isize)n));
            }
        }
    }

    textbox_select_all(&app->search_panel_box);
    npr_tabs_reset_focus();
    app->focus = FOCUS_SEARCH_PANEL;
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
}

void note_search_panel_handle_input(NoteApp *app, const OS_Input *inp, b32 *out_needs_redraw) {
    if (!app || !inp || !app->show_search_panel || app->focus != FOCUS_SEARCH_PANEL) return;

    if (!inp->ime_active) {
        for (isize i = 0; i < inp->key_count; ++i) {
            OS_Key k = inp->keys[i].key;
            if (k == OS_KEY_ESCAPE) {
                app->show_search_panel = 0;
                app->focus = FOCUS_EDITOR;
                app->fast_paint.valid = 0;
                if (out_needs_redraw) *out_needs_redraw = 1;
                return;
            }
            if (k == OS_KEY_DOWN && g_nsp_cache.hit_count > 0) {
                g_nsp_cache.sel_idx = i32_min(g_nsp_cache.hit_count - 1, g_nsp_cache.sel_idx + 1);
                if (out_needs_redraw) *out_needs_redraw = 1;
            } else if (k == OS_KEY_UP && g_nsp_cache.hit_count > 0) {
                g_nsp_cache.sel_idx = i32_max(0, g_nsp_cache.sel_idx - 1);
                if (out_needs_redraw) *out_needs_redraw = 1;
            }
        }
    }

    b32 did_rep = 0;
    if (npr_tabs_handle_input(app, inp, out_needs_redraw, &did_rep)) {
        if (did_rep) {
            nsp_reset_scroll(app);
            g_nsp_cache.tabs_sig = 0;
        }
        return;
    }

    b32 submit = 0;
    if (textbox_handle_input(&app->search_panel_box, inp, &app->frame, &submit)) {
        nsp_reset_scroll(app);
        g_nsp_cache.tabs_sig = 0;
        if (out_needs_redraw) *out_needs_redraw = 1;
    }

    if (submit) {
        nsp_ensure_results(app);
        if (g_nsp_cache.hit_count > 0) {
            i32 idx = i32_clamp(0, g_nsp_cache.sel_idx, g_nsp_cache.hit_count - 1);
            if (nsp_jump_to_hit(app, &g_nsp_cache.hits[idx]) && out_needs_redraw) {
                *out_needs_redraw = 1;
            }
        }
    }
}

static void nsp_draw_header(NoteUi *ui, Rect hdr_r, i32 f12) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 gap_s = ui_sc(z, (f32)NSP_GAP_S, NSP_GAP_XS);
    i32 gap_m = ui_sc(z, (f32)NSP_GAP_M, NSP_GAP_S);
    i32 pad_y = ui_sc(z, (f32)NSP_PAD_Y, NSP_GAP_XS);

    draw_rect_fill(c, hdr_r, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(hdr_r, 1), th->bar_border);

    Rect row = rect_pad_xy(hdr_r, gap_m, pad_y);

    if (hdr_r.w >= NSP_TITLE_SHOW_MIN) {
        Str title = STR("Find in Open Tabs");
        i32 tw = os_text_width(OS_FONT_BOLD, f12, title);
        Rect tr = rect_cut_left(&row, tw);
        draw_text(c, OS_FONT_BOLD, f12, tr.x, tr.y + (tr.h - fm12.line_height) / 2, title, th->text);
        (void)rect_cut_left(&row, gap_m);
    }

    i32 box_w = i32_min(ui_sc(z, (f32)NSP_BOX_W_DP, NSP_BOX_MIN_W),
                        i32_max(NSP_BOX_MIN_W, row.w / NSP_BOX_W_DIV));
    Rect box_r = rect_cut_left(&row, box_w);
    Rect clr_r = rect_make(0, 0, 0, 0);
    if (app->search_panel_box.len > 0 && box_r.w > box_r.h * 2) {
        clr_r = rect_cut_right(&box_r, box_r.h);
    }
    if (ui_textbox(&ui->f, box_r, &app->search_panel_box, STR("Search open tabs\xE2\x80\xA6"),
                   app->focus == FOCUS_SEARCH_PANEL && !npr_tabs_is_replace_focused())) {
        app->focus = FOCUS_SEARCH_PANEL;
        npr_tabs_reset_focus();
        app->anchors.textbox_clicked = 1;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    if (clr_r.w > 0 && ui_icon_button(&ui->f, clr_r, DRAW_ICON_CLOSE, 1, 0, 0, 1).clicked) {
        textbox_clear(&app->search_panel_box);
        nsp_reset_scroll(app);
        g_nsp_cache.tabs_sig = 0;
        app->focus = FOCUS_SEARCH_PANEL;
        npr_tabs_reset_focus();
        app->anchors.textbox_clicked = 1;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_left(&row, gap_s);

    Rect aa_r = rect_cut_left(&row, nsp_btn_w(z, f12, STR("Aa")));
    UiBtnResult aa_res = ui_button(&ui->f, aa_r, STR("Aa"), f12, 1, app->find_case_sensitive, 1, 0);
    if (aa_res.hovered) {
        app->anchors.hit_tooltip = 1;
        note_set_hover_tooltip(app, STR("Match Case"), aa_r.x + aa_r.w / 2, aa_r.y + aa_r.h, 1, ui->now_sec);
    }
    if (aa_res.clicked) {
        app->find_case_sensitive = !app->find_case_sensitive;
        app->find_query_hash = 0;
        nsp_reset_scroll(app);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_left(&row, gap_s);

    Rect ww_r = rect_cut_left(&row, nsp_btn_w(z, f12, STR("W")));
    UiBtnResult ww_res = ui_button(&ui->f, ww_r, STR("W"), f12, 1, app->find_whole_word, 1, 0);
    if (ww_res.hovered) {
        app->anchors.hit_tooltip = 1;
        note_set_hover_tooltip(app, STR("Match Whole Word"), ww_r.x + ww_r.w / 2, ww_r.y + ww_r.h, 1, ui->now_sec);
    }
    if (ww_res.clicked) {
        app->find_whole_word = !app->find_whole_word;
        app->find_query_hash = 0;
        nsp_reset_scroll(app);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_left(&row, gap_s);

    Rect re_r = rect_cut_left(&row, nsp_btn_w(z, f12, STR(".*")));
    UiBtnResult re_res = ui_button(&ui->f, re_r, STR(".*"), f12, 1, app->find_regex, 1, 0);
    if (re_res.hovered) {
        app->anchors.hit_tooltip = 1;
        note_set_hover_tooltip(app, STR("Regular Expression"), re_r.x + re_r.w / 2, re_r.y + re_r.h, 1, ui->now_sec);
    }
    if (re_res.clicked) {
        app->find_regex = !app->find_regex;
        app->find_query_hash = 0;
        nsp_reset_scroll(app);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }

    Rect cls_r = rect_cut_right(&row, row.h);
    if (ui_icon_button(&ui->f, cls_r, DRAW_ICON_CLOSE, 1, 0, 0, 1).clicked) {
        app->show_search_panel = 0;
        if (app->focus == FOCUS_SEARCH_PANEL) app->focus = FOCUS_EDITOR;
        app->fast_paint.valid = 0;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }

    if (row.w > NSP_BADGE_MIN_W) {
        (void)rect_cut_left(&row, gap_m);
        Str badge = STR_EMPTY;
        Color bcol = th->muted_text;
        if (g_nsp_cache.bad_regex) {
            badge = STR("Invalid regex");
            bcol = th->danger_fg;
        } else if (app->search_panel_box.len <= 0) {
            badge = STR("Type to search");
        } else if (g_nsp_cache.truncated) {
            badge = str_fmt(&app->frame, "%d+ matches in %d tab%s",
                            g_nsp_cache.hit_count, g_nsp_cache.matched_tabs,
                            g_nsp_cache.matched_tabs == 1 ? "" : "s");
        } else {
            badge = str_fmt(&app->frame, "%d match%s in %d tab%s",
                            g_nsp_cache.hit_count, g_nsp_cache.hit_count == 1 ? "" : "es",
                            g_nsp_cache.matched_tabs, g_nsp_cache.matched_tabs == 1 ? "" : "s");
            if (g_nsp_cache.hit_count == 0) bcol = th->danger_fg;
        }
        char ell_b[NOTE_STATUS_CAP];
        Str show = ui_ellipsize_text(badge, OS_FONT_REGULAR, f12, row.w, ell_b, (isize)sizeof(ell_b));
        if (show.len > 0) {
            canvas_push_clip(c, row);
            draw_text(c, OS_FONT_REGULAR, f12, row.x, row.y + (row.h - fm12.line_height) / 2, show, bcol);
            canvas_pop_clip(c);
        }
    }
}

void note_search_panel_draw(NoteUi *ui, Rect dock_r) {
    if (!ui || !ui->app || !ui->f.c || dock_r.w <= 0 || dock_r.h <= 0) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    nsp_ensure_results(app);

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 hdr_h = ui_sc(z, app->tw.find_bar_h, NSP_MIN_HDR_H);
    i32 row_h = ui_sc(z, (f32)NSP_ROW_H_DP, NSP_ROW_H_MIN);
    i32 sb_w = ui_sc(z, app->tw.sbar_w, NSP_VBAR_MIN_W);

    note_surface_begin(c, NOTE_WT_DOCK_PANEL, STR("search_panel"), dock_r, UI_WF_NONE);
    draw_rect_fill(c, dock_r, th->bg);
    draw_rect_fill(c, rect_get_top(dock_r, 1), th->bar_border);

    Rect rem = rect_make(dock_r.x, dock_r.y + 1, dock_r.w, i32_max(0, dock_r.h - 1));
    Rect hdr_r = rect_cut_top(&rem, i32_min(hdr_h, rem.h));
    nsp_draw_header(ui, hdr_r, f12);
    b32 did_rep = 0;
    npr_draw_tabs_replace_row(ui, &rem, hdr_h, f12, g_nsp_cache.hit_count,
                              g_nsp_cache.bad_regex, &did_rep);
    if (did_rep) {
        nsp_reset_scroll(app);
        g_nsp_cache.tabs_sig = 0;
    }

    Rect body_r = rem;
    if (body_r.h <= 0 || body_r.w <= 0) {
        note_surface_end(c);
        return;
    }

    i32 count = g_nsp_cache.hit_count;
    f32 content_h = (f32)count * (f32)row_h;
    f32 view_h = (f32)body_r.h;
    f32 max_y = f32_max(0.0f, content_h - view_h);

    (void)ui_scroll_wheel_step(&app->search_panel_scroll, inp, body_r, max_y, (f32)(row_h * NSP_WHEEL_ROWS),
                               note_effective_scroll_speed(app), ui->f.dt, app->scroll_smooth,
                               ui->f.allow_input, &app->animating, ui->f.needs_redraw);

    Rect sbar_r = rect_make(0, 0, 0, 0);
    Rect list_r = body_r;
    if (max_y > 1.0f && list_r.w > sb_w * 2) {
        sbar_r = rect_cut_right(&list_r, sb_w);
    }

    if (count <= 0) {
        Str empty = g_nsp_cache.bad_regex
                        ? STR("Invalid regular expression")
                        : (app->search_panel_box.len > 0
                               ? STR("No matches found in open tabs")
                               : STR("Enter a search query to scan all open tabs"));
        OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
        i32 ew = os_text_width(OS_FONT_REGULAR, f12, empty);
        i32 ex = list_r.x + i32_max(NSP_GAP_M, (list_r.w - ew) / 2);
        i32 ey = list_r.y + (list_r.h - fm12.line_height) / 2;
        canvas_push_clip(c, list_r);
        draw_text(c, OS_FONT_REGULAR, f12, ex, ey, empty,
                  g_nsp_cache.bad_regex ? th->danger_fg : th->muted_text);
        canvas_pop_clip(c);
        note_surface_end(c);
        return;
    }

    i32 pad_x = ui_sc(z, (f32)NSP_GAP_M, NSP_GAP_S);
    i32 snip_gap = ui_sc(z, (f32)NSP_SNIP_GAP_X, NSP_SNIP_GAP_MIN);
    i32 scroll_px = (i32)app->search_panel_scroll.cur_y;
    i32 first_i = i32_max(0, scroll_px / row_h);
    i32 last_i = i32_min(count, (scroll_px + list_r.h + row_h - 1) / row_h + 1);
    OS_FontMetrics fm_reg = os_font_metrics(OS_FONT_REGULAR, f12);
    OS_FontMetrics fm_mono = os_font_metrics(OS_FONT_MONO, f12);

    i32 clicked_hit = IDX_NONE;
    canvas_push_clip(c, list_r);
    for (i32 i = first_i; i < last_i; ++i) {
        const NoteSearchHit *h = &g_nsp_cache.hits[i];
        Rect rr = rect_make(list_r.x, list_r.y + i * row_h - scroll_px, list_r.w, row_h);
        b32 is_sel = (i == g_nsp_cache.sel_idx) ? 1 : 0;

        UiBtnResult rres = ui_list_row(&ui->f, rr, STR_EMPTY, STR_EMPTY, f12, is_sel, 1);
        if (rres.clicked) clicked_hit = i;

        b32 sel_fg = (is_sel && !rres.hovered) ? 1 : 0;
        const char *title = "Tab";
        i32 tidx = note_app_find_tab_by_uid(app, h->tab_uid);
        if (tidx >= 0 && tidx < app->tab_count && app->tabs[tidx].display_title[0]) {
            title = app->tabs[tidx].display_title;
        }
        char loc_raw[NSP_TITLE_BUF_CAP];
        cstr_fmt(loc_raw, (isize)sizeof(loc_raw), "[%s : %lld]", title, (i64)(h->line_idx + 1));

        i32 max_loc_w = i32_max(NSP_LOC_MIN_W, rr.w / NSP_LOC_MAX_DIV);
        char loc_ell[NSP_TITLE_BUF_CAP];
        Str loc_s = ui_ellipsize_text(str_from_cstr(loc_raw), OS_FONT_BOLD, f12,
                                      max_loc_w, loc_ell, (isize)sizeof(loc_ell));
        i32 loc_w = os_text_width(OS_FONT_BOLD, f12, loc_s);
        i32 loc_x = rr.x + pad_x;
        i32 loc_y = rr.y + (rr.h - fm_reg.line_height) / 2;

        canvas_push_clip(c, rr);
        draw_text(c, OS_FONT_BOLD, f12, loc_x, loc_y, loc_s, sel_fg ? th->accent_fg : th->gutter_cur_fg);

        i32 sn_x = loc_x + loc_w + snip_gap;
        i32 sn_avail = (rr.x + rr.w - pad_x) - sn_x;
        if (sn_avail > pad_x && h->snippet_len > 0) {
            Str snip = str_make(h->snippet, (isize)h->snippet_len);
            i32 sn_y = rr.y + (rr.h - fm_mono.line_height) / 2;
            Rect sn_clip = rect_make(sn_x, rr.y, sn_avail, rr.h);
            canvas_push_clip(c, sn_clip);
            if (h->snip_match_hi > h->snip_match_lo) {
                i32 hx0 = sn_x + os_text_width(OS_FONT_MONO, f12, str_slice(snip, 0, h->snip_match_lo));
                i32 hx1 = sn_x + os_text_width(OS_FONT_MONO, f12, str_slice(snip, 0, h->snip_match_hi));
                draw_rect_fill(c, rect_make(hx0, rr.y + NSP_HL_PAD_Y,
                                            i32_max(2, hx1 - hx0),
                                            i32_max(2, rr.h - NSP_HL_PAD_Y * 2)),
                               th->find_cur_bg);
            }
            draw_text(c, OS_FONT_MONO, f12, sn_x, sn_y, snip, sel_fg ? th->accent_fg : th->text);
            canvas_pop_clip(c);
        }
        canvas_pop_clip(c);
    }
    canvas_pop_clip(c);

    if (sbar_r.w > 0) {
        ui_scrollbar(&ui->f, sbar_r, content_h, view_h, &app->search_panel_scroll);
    }

    if (clicked_hit >= 0 && clicked_hit < count) {
        g_nsp_cache.sel_idx = clicked_hit;
        (void)nsp_jump_to_hit(app, &g_nsp_cache.hits[clicked_hit]);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }

    note_surface_end(c);
}
