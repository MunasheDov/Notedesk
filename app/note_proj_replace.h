#pragma once

/*
 * app/note_proj_replace.h — Project-Wide Folder Replace, Open-Tab Search Awareness
 * & Open-Tabs Replace Engine + UI (Pure C11).
 *
 * Included by app/note_proj_search.h (with NOTE_PROJ_SEARCH_TYPES_READY) and
 * app/note_search_panel.h (within app/note_views.c).
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, 0 verify-ui violations.
 */

#include "app/note_ui.h"
#include "base/base_regex.h"

extern i32 doc_replace_all_range_ex(NoteDoc *d, Str query, Str replacement, b32 case_sensitive,
                                    b32 whole_word, b32 preserve_case, i64 range_lo, i64 range_hi,
                                    f64 now_sec);
extern i32 doc_replace_all_regex_ex(NoteDoc *d, Str pattern, Str replacement,
                                    b32 case_sensitive, b32 whole_word, b32 preserve_case,
                                    i64 range_lo, i64 range_hi, f64 now_sec,
                                    b32 *out_bad_regex, char *err_out, isize err_cap);

enum {
    NPR_MAX_OUT_BYTES   = 16 * 1024 * 1024,
    NPR_INIT_OUT_CAP    = 4096,
    NPR_BIN_PROBE_LEN   = 512,
    NPR_ASCII_DEL       = 0x7F,
    NPR_REP_BOX_W_DP    = 220,
    NPR_REP_BOX_MIN_W   = 100,
    NPR_REP_BOX_DIV     = 3,
    NPR_GAP_XS          = 2,
    NPR_GAP_S           = 4,
    NPR_GAP_M           = 8,
    NPR_PAD_Y           = 4,
    NPR_BTN_PAD_DP      = 10,
    NPR_BTN_PAD_MIN     = 6,
    NPR_MIN_BODY_H      = 20,
};

typedef struct {
    u8   *data;
    isize len;
    isize cap;
    b32   failed;
} NprGrowBuf;

typedef struct {
    TextBox replace_box;
    b32     focus_replace;
} NprTabsState;

static NprTabsState g_npr_tabs;

/* Public entrypoints (callable from UI and unit tests) */
i32 note_proj_replace_open_tabs(NoteApp *app, Str query, Str replacement,
                                b32 case_sens, b32 whole_word, b32 use_regex,
                                f64 now_sec, i32 *out_tabs_changed);

/* ---- Core Path, Word & Buffer Replace Helpers ---- */

static inline b32 npr_is_sep(char ch) {
    return (ch == '/' || ch == '\\') ? 1 : 0;
}

static inline b32 npr_is_word_byte(u8 ch) {
    return (ascii_is_alnum(ch) || ch == '_' || ch > (u8)NPR_ASCII_DEL) ? 1 : 0;
}

static b32 npr_path_eq(const char *a, const char *b) {
    if (!a || !b || !a[0] || !b[0]) return 0;
    isize ia = 0;
    isize ib = 0;
    while (a[ia] && b[ib]) {
        char ca = npr_is_sep(a[ia]) ? '/' : a[ia];
        char cb = npr_is_sep(b[ib]) ? '/' : b[ib];
#ifdef _WIN32
        ca = (char)ascii_lower((u8)ca);
        cb = (char)ascii_lower((u8)cb);
#endif
        if (ca != cb) return 0;
        ia++;
        ib++;
        if (ca == '/') {
            while (a[ia] && npr_is_sep(a[ia])) ia++;
            while (b[ib] && npr_is_sep(b[ib])) ib++;
        }
    }
    while (a[ia] && npr_is_sep(a[ia])) ia++;
    while (b[ib] && npr_is_sep(b[ib])) ib++;
    return (!a[ia] && !b[ib]) ? 1 : 0;
}

static b32 npr_lit_eq(const u8 *a, const u8 *b, isize len, b32 cs) {
    if (cs) return mem_eq(a, b, (usize)len);
    for (isize i = 0; i < len; ++i) {
        if (ascii_lower(a[i]) != ascii_lower(b[i])) return 0;
    }
    return 1;
}

static b32 npr_word_ok(Str text, isize lo, isize hi) {
    if (hi <= lo) return 1;
    if (npr_is_word_byte(text.data[lo]) && lo > 0 && npr_is_word_byte(text.data[lo - 1])) return 0;
    if (npr_is_word_byte(text.data[hi - 1]) && hi < text.len && npr_is_word_byte(text.data[hi])) return 0;
    return 1;
}

static isize npr_step_utf8(Str s, isize pos) {
    if (pos >= s.len) return s.len + 1;
    const u8 *p = s.data + pos;
    (void)utf8_next(&p, s.data + s.len);
    isize next = (isize)(p - s.data);
    return (next > pos) ? next : (pos + 1);
}

static b32 npr_gb_reserve(NprGrowBuf *gb, isize add) {
    if (gb->failed || add < 0) {
        gb->failed = 1;
        return 0;
    }
    if (add == 0) return 1;
    if (add > (isize)NPR_MAX_OUT_BYTES - gb->len) {
        gb->failed = 1;
        return 0;
    }
    isize need = gb->len + add;
    if (need <= gb->cap) return 1;
    isize ncap = (gb->cap > 0) ? gb->cap : (isize)NPR_INIT_OUT_CAP;
    while (ncap < need) {
        if (ncap >= (isize)NPR_MAX_OUT_BYTES / 2) {
            ncap = (isize)NPR_MAX_OUT_BYTES;
            break;
        }
        ncap *= 2;
    }
    if (ncap < need) ncap = need;
    u8 *nb = (u8 *)os_mem_realloc(gb->data, (usize)ncap);
    if (!nb) {
        gb->failed = 1;
        return 0;
    }
    gb->data = nb;
    gb->cap = ncap;
    return 1;
}

static b32 npr_gb_append(NprGrowBuf *gb, const u8 *src, isize len) {
    if (len <= 0) return !gb->failed;
    if (!npr_gb_reserve(gb, len)) return 0;
    mem_copy(gb->data + gb->len, src, (usize)len);
    gb->len += len;
    return 1;
}

static b32 npr_gb_expand_regex(NprGrowBuf *gb, Str repl, Str line,
                               const BaseRegexSpan *caps, i32 ncaps) {
    isize need = base_regex_expand_replace(repl, line, caps, ncaps, 0, 0);
    if (need <= 0) return 1;
    if (!npr_gb_reserve(gb, need + 1)) return 0;
    isize got = base_regex_expand_replace(repl, line, caps, ncaps,
                                          (char *)(gb->data + gb->len), need + 1);
    gb->len += got;
    return 1;
}

static i32 npr_replace_buf(const u8 *src, isize len, Str query, Str repl,
                           b32 cs, b32 ww, const BaseRegex *re,
                           u8 **out_bytes, isize *out_len) {
    if (out_bytes) *out_bytes = 0;
    if (out_len) *out_len = 0;
    if (!src || len <= 0 || query.len <= 0) return 0;

    isize probe = isize_min(len, (isize)NPR_BIN_PROBE_LEN);
    for (isize i = 0; i < probe; ++i) {
        if (src[i] == 0u) return 0;
    }

    NprGrowBuf out = {0};
    i32 count = 0;

    if (re) {
        BaseRegexSpan caps[BASE_REGEX_MAX_CAPS];
        isize off = 0;
        isize emitted_all = 0;
        while (off < len && !out.failed) {
            isize ls = off;
            while (off < len && src[off] != '\n') off++;
            isize eol_s = off;
            if (off < len && src[off] == '\n') off++;
            if (eol_s > ls && src[eol_s - 1] == '\r') eol_s--;

            Str line = str_make(src + ls, eol_s - ls);
            for (isize lp = 0; lp <= line.len && !out.failed;) {
                i32 ncaps = 0;
                if (!base_regex_find(re, line, lp, 1, 1, caps, &ncaps)) break;
                isize m0 = caps[0].start;
                isize m1 = caps[0].end;
                if (m0 < 0 || m1 < m0 || m1 > line.len) break;
                if (!ww || npr_word_ok(line, m0, m1)) {
                    if (count == 0 && !npr_gb_reserve(&out, len)) break;
                    if (!npr_gb_append(&out, src + emitted_all, (ls + m0) - emitted_all)) break;
                    if (!npr_gb_expand_regex(&out, repl, line, caps, ncaps)) break;
                    emitted_all = ls + m1;
                    if (count < I32_MAX) count++;
                    lp = (m1 > m0) ? m1 : npr_step_utf8(line, m0);
                } else {
                    lp = npr_step_utf8(line, m0);
                }
            }
        }
        if (count > 0 && !out.failed) {
            (void)npr_gb_append(&out, src + emitted_all, len - emitted_all);
        }
    } else if (len >= query.len) {
        Str full = str_make(src, len);
        u8 first = cs ? query.data[0] : ascii_lower(query.data[0]);
        isize lim = len - query.len;
        isize emitted = 0;
        for (isize i = 0; i <= lim && !out.failed;) {
            u8 c0 = cs ? src[i] : ascii_lower(src[i]);
            if (c0 == first && npr_lit_eq(src + i, query.data, query.len, cs) &&
                (!ww || npr_word_ok(full, i, i + query.len))) {
                if (count == 0 && !npr_gb_reserve(&out, len)) break;
                if (!npr_gb_append(&out, src + emitted, i - emitted)) break;
                if (!npr_gb_append(&out, repl.data, repl.len)) break;
                emitted = i + query.len;
                if (count < I32_MAX) count++;
                i += query.len;
                continue;
            }
            i++;
        }
        if (count > 0 && !out.failed) {
            (void)npr_gb_append(&out, src + emitted, len - emitted);
        }
    }

    if (count <= 0 || out.failed) {
        os_mem_free(out.data);
        return 0;
    }
    if (out_bytes) *out_bytes = out.data;
    else os_mem_free(out.data);
    if (out_len) *out_len = out.len;
    return count;
}

static i32 npr_replace_open_tab(NoteTab *tab, Str query, Str repl,
                                b32 cs, b32 ww, b32 use_regex, f64 now_sec,
                                b32 *out_bad_regex) {
    if (!tab || tab->is_diff || tab->doc.is_binary || tab->doc.total_bytes <= 0) return 0;
    i32 n = 0;
    if (use_regex) {
        n = doc_replace_all_regex_ex(&tab->doc, query, repl, cs, ww, 0,
                                     0, IDX_NONE, now_sec, out_bad_regex, 0, 0);
    } else {
        n = doc_replace_all_range_ex(&tab->doc, query, repl, cs, ww, 0,
                                     0, IDX_NONE, now_sec);
    }
    if (n > 0) {
        tab->max_scroll_valid = 0;
        if (tab->is_scratch && tab->scratch_dirty_since <= 0.0) {
            tab->scratch_dirty_since = (now_sec > 0.0) ? now_sec : 1.0;
        }
    }
    return n;
}

static inline i32 npr_btn_w(f32 z, i32 fpx, Str lbl) {
    return os_text_width(OS_FONT_BOLD, fpx, lbl) + ui_sc(z, (f32)NPR_BTN_PAD_DP, NPR_BTN_PAD_MIN);
}

/* ---- Replace in Open Tabs Engine & UI ---- */

i32 note_proj_replace_open_tabs(NoteApp *app, Str query, Str replacement,
                                b32 case_sens, b32 whole_word, b32 use_regex,
                                f64 now_sec, i32 *out_tabs_changed) {
    if (out_tabs_changed) *out_tabs_changed = 0;
    if (!app || query.len <= 0 || !app->tabs || app->tab_count <= 0) return 0;

    if (use_regex) {
        BaseRegex probe;
        mem_zero(&probe, sizeof(probe));
        if (!base_regex_compile(&probe, query, !case_sens, 0, 0)) {
            app->find_regex_err = 1;
            note_app_set_status(app, "Invalid regular expression");
            return 0;
        }
        base_regex_free(&probe);
    }

    i32 total_matches = 0;
    i32 total_tabs = 0;
    for (i32 i = 0; i < app->tab_count; ++i) {
        b32 bad = 0;
        i32 n = npr_replace_open_tab(&app->tabs[i], query, replacement,
                                     case_sens, whole_word, use_regex, now_sec, &bad);
        if (bad) {
            app->find_regex_err = 1;
            note_app_set_status(app, "Invalid regular expression");
            return 0;
        }
        if (n > 0) {
            total_matches += n;
            total_tabs++;
        }
    }

    app->find_regex_err = 0;
    app->find_query_hash = 0;
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
    note_app_set_status_fmt(app, "Replaced %d match%s across %d tab%s",
                            total_matches, total_matches == 1 ? "" : "es",
                            total_tabs, total_tabs == 1 ? "" : "s");
    if (out_tabs_changed) *out_tabs_changed = total_tabs;
    return total_matches;
}

static void npr_tabs_reset_focus(void) {
    g_npr_tabs.focus_replace = 0;
}

static b32 npr_tabs_is_replace_focused(void) {
    return g_npr_tabs.focus_replace;
}

static b32 npr_tabs_handle_input(NoteApp *app, const OS_Input *inp,
                                 b32 *out_needs_redraw, b32 *out_did_replace) {
    if (out_did_replace) *out_did_replace = 0;
    if (!app || !inp) return 0;

    if (!inp->ime_active) {
        for (isize i = 0; i < inp->key_count; ++i) {
            if (inp->keys[i].key == OS_KEY_TAB) {
                g_npr_tabs.focus_replace = !g_npr_tabs.focus_replace;
                textbox_select_all(g_npr_tabs.focus_replace ? &g_npr_tabs.replace_box
                                                            : &app->search_panel_box);
                if (out_needs_redraw) *out_needs_redraw = 1;
                return 1;
            }
        }
    }

    if (!g_npr_tabs.focus_replace) return 0;

    b32 submit = 0;
    if (textbox_handle_input(&g_npr_tabs.replace_box, inp, &app->frame, &submit)) {
        if (out_needs_redraw) *out_needs_redraw = 1;
    }
    if (submit && app->search_panel_box.len > 0) {
        (void)note_proj_replace_open_tabs(app, textbox_str(&app->search_panel_box),
                                          textbox_str(&g_npr_tabs.replace_box),
                                          app->find_case_sensitive, app->find_whole_word,
                                          app->find_regex, app->last_time_sec, 0);
        if (out_did_replace) *out_did_replace = 1;
        if (out_needs_redraw) *out_needs_redraw = 1;
    }
    return 1;
}

static b32 npr_draw_replace_bar_common(NoteUi *ui, Rect *io_rem, i32 hdr_h, i32 f12,
                                       TextBox *rep_box, Str placeholder, b32 is_focused,
                                       b32 can_rep, b32 *out_focused_click) {
    if (out_focused_click) *out_focused_click = 0;
    if (!ui || !ui->app || !io_rem || io_rem->h <= hdr_h + NPR_MIN_BODY_H) return 0;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 gap_s = ui_sc(z, (f32)NPR_GAP_S, NPR_GAP_XS);
    i32 gap_m = ui_sc(z, (f32)NPR_GAP_M, NPR_GAP_S);
    i32 pad_y = ui_sc(z, (f32)NPR_PAD_Y, NPR_GAP_XS);

    Rect bar = rect_cut_top(io_rem, hdr_h);
    draw_rect_fill(c, bar, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(bar, 1), th->bar_border);
    Rect row = rect_pad_xy(bar, gap_m, pad_y);

    Str lbl = STR("Replace:");
    Rect lr = rect_cut_left(&row, os_text_width(OS_FONT_BOLD, f12, lbl));
    draw_text(c, OS_FONT_BOLD, f12, lr.x, lr.y + (lr.h - fm12.line_height) / 2, lbl, th->text);
    (void)rect_cut_left(&row, gap_s);

    i32 bw = i32_min(ui_sc(z, (f32)NPR_REP_BOX_W_DP, NPR_REP_BOX_MIN_W),
                     i32_max(NPR_REP_BOX_MIN_W, row.w / NPR_REP_BOX_DIV));
    Rect box_r = rect_cut_left(&row, bw);
    Rect clr_r = (rep_box->len > 0 && box_r.w > box_r.h * 2)
                     ? rect_cut_right(&box_r, box_r.h) : rect_make(0, 0, 0, 0);
    if (ui_textbox(&ui->f, box_r, rep_box, placeholder, is_focused)) {
        if (out_focused_click) *out_focused_click = 1;
    }
    if (clr_r.w > 0 && ui_icon_button(&ui->f, clr_r, DRAW_ICON_CLOSE, 1, 0, 0, 1).clicked) {
        textbox_clear(rep_box);
        if (out_focused_click) *out_focused_click = 1;
    }
    (void)rect_cut_left(&row, gap_s);

    Str btn_lbl = STR("Replace All");
    Rect btn_r = rect_cut_left(&row, npr_btn_w(z, f12, btn_lbl));
    return (ui_button(&ui->f, btn_r, btn_lbl, f12, can_rep, 0, 1, 0).clicked && can_rep) ? 1 : 0;
}

static void npr_draw_tabs_replace_row(NoteUi *ui, Rect *io_rem, i32 hdr_h, i32 f12,
                                      i32 hit_cnt, b32 bad_re, b32 *out_did_replace) {
    if (out_did_replace) *out_did_replace = 0;
    if (!ui || !ui->app) return;
    NoteApp *app = ui->app;
    b32 focused_click = 0;
    b32 can_rep = (app->search_panel_box.len > 0 && !bad_re && hit_cnt > 0) ? 1 : 0;
    b32 clicked = npr_draw_replace_bar_common(
        ui, io_rem, hdr_h, f12, &g_npr_tabs.replace_box,
        STR("Replace in open tabs\xE2\x80\xA6"),
        app->focus == FOCUS_SEARCH_PANEL && g_npr_tabs.focus_replace,
        can_rep, &focused_click);
    if (focused_click) {
        app->focus = FOCUS_SEARCH_PANEL;
        g_npr_tabs.focus_replace = 1;
        app->anchors.textbox_clicked = 1;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    if (clicked) {
        (void)note_proj_replace_open_tabs(app, textbox_str(&app->search_panel_box),
                                          textbox_str(&g_npr_tabs.replace_box),
                                          app->find_case_sensitive, app->find_whole_word,
                                          app->find_regex, ui->now_sec, 0);
        if (out_did_replace) *out_did_replace = 1;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
}

/* ---- Folder Search Open-Tab Snapshots & Project-Wide Replace ---- */

#ifdef NOTE_PROJ_SEARCH_TYPES_READY

typedef struct {
    char  path[PATH_CAP];
    u8   *bytes;
    isize len;
} NprOpenSnap;

typedef struct {
    i32         count;
    NprOpenSnap items[NOTE_MAX_TABS];
} NprOpenSnapList;

typedef struct {
    const NoteProjSearch *owner;
    b32                   replace_open;
    b32                   focus_replace;
    TextBox               replace_box;
    NprOpenSnapList      *pending_snaps;
} NprFolderState;

static NprFolderState g_npr_fld;

i32 note_proj_replace_folder(NoteApp *app, Str replacement, f64 now_sec, i32 *out_files_changed);

static void npr_snap_free(NprOpenSnapList *list) {
    if (!list) return;
    for (i32 i = 0; i < list->count; ++i) {
        os_mem_free(list->items[i].bytes);
    }
    os_mem_free(list);
}

static NprOpenSnapList *npr_snap_capture(const NoteApp *app) {
    if (!app || !app->tabs || app->tab_count <= 0) return 0;
    i32 dirty_n = 0;
    for (i32 i = 0; i < app->tab_count && i < NOTE_MAX_TABS; ++i) {
        const NoteTab *t = &app->tabs[i];
        if (!t->is_scratch && !t->is_diff && !t->is_virtual_doc && !t->doc.is_binary &&
            t->path[0] && t->doc.dirty && t->doc.total_bytes <= (i64)NPS_MAX_FILE_BYTES) {
            dirty_n++;
        }
    }
    if (dirty_n <= 0) return 0;

    NprOpenSnapList *list = (NprOpenSnapList *)os_mem_calloc(1, sizeof(NprOpenSnapList));
    if (!list) return 0;

    for (i32 i = 0; i < app->tab_count && list->count < NOTE_MAX_TABS; ++i) {
        const NoteTab *t = &app->tabs[i];
        if (t->is_scratch || t->is_diff || t->is_virtual_doc || t->doc.is_binary ||
            !t->path[0] || !t->doc.dirty || t->doc.total_bytes > (i64)NPS_MAX_FILE_BYTES) {
            continue;
        }
        NprOpenSnap *s = &list->items[list->count];
        cstr_copy_cstr(s->path, PATH_CAP, t->path);
        isize len = (isize)i64_max(0, t->doc.total_bytes);
        if (len > 0) {
            u8 *buf = (u8 *)os_mem_alloc((usize)len);
            if (!buf) continue;
            i64 got = doc_read_bytes(&t->doc, 0, buf, (i64)len);
            s->bytes = buf;
            s->len = (isize)i64_max(0, got);
        } else {
            s->bytes = 0;
            s->len = 0;
        }
        list->count++;
    }
    if (list->count <= 0) {
        os_mem_free(list);
        return 0;
    }
    return list;
}

static void npr_snap_set_pending_locked(const NoteProjSearch *ps, NprOpenSnapList *snaps) {
    if (g_npr_fld.pending_snaps) {
        npr_snap_free(g_npr_fld.pending_snaps);
        g_npr_fld.pending_snaps = 0;
    }
    g_npr_fld.owner = ps;
    g_npr_fld.pending_snaps = snaps;
}

static NprOpenSnapList *npr_snap_take_pending_locked(const NoteProjSearch *ps) {
    if (g_npr_fld.owner != ps) return 0;
    NprOpenSnapList *s = g_npr_fld.pending_snaps;
    g_npr_fld.pending_snaps = 0;
    return s;
}

static b32 npr_scan_read_or_snap(const NprOpenSnapList *snaps, const char *path, i64 disk_size,
                                 u8 **out_data, isize *out_len, b32 *out_need_free) {
    *out_data = 0;
    *out_len = 0;
    *out_need_free = 0;
    if (snaps) {
        for (i32 i = 0; i < snaps->count; ++i) {
            if (npr_path_eq(snaps->items[i].path, path)) {
                *out_data = snaps->items[i].bytes;
                *out_len = snaps->items[i].len;
                *out_need_free = 0;
                return (snaps->items[i].bytes && snaps->items[i].len > 0) ? 1 : 0;
            }
        }
    }
    if (disk_size <= 0 || disk_size > NPS_MAX_FILE_BYTES) return 0;
    if (os_fs_read_file(path, NPS_MAX_FILE_BYTES, out_data, out_len) && *out_data && *out_len > 0) {
        *out_need_free = 1;
        return 1;
    }
    if (*out_data) {
        os_mem_free(*out_data);
        *out_data = 0;
    }
    return 0;
}

static void npr_folder_on_open(const NoteProjSearch *ps) {
    if (g_npr_fld.owner != ps) {
        g_npr_fld.owner = ps;
        g_npr_fld.replace_open = 0;
    }
    g_npr_fld.focus_replace = 0;
}

static void npr_folder_free(const NoteProjSearch *ps) {
    if (g_npr_fld.owner == ps) {
        npr_snap_free(g_npr_fld.pending_snaps);
        g_npr_fld.pending_snaps = 0;
        g_npr_fld.owner = 0;
        g_npr_fld.replace_open = 0;
        g_npr_fld.focus_replace = 0;
    }
}

static void npr_folder_clear_focus(void) {
    g_npr_fld.focus_replace = 0;
}

static b32 npr_folder_is_replace_focused(void) {
    return (g_npr_fld.replace_open && g_npr_fld.focus_replace) ? 1 : 0;
}

static void npr_folder_cycle_tab(NoteProjSearch *ps) {
    if (!g_npr_fld.replace_open) {
        ps->focus_glob = !ps->focus_glob;
        g_npr_fld.focus_replace = 0;
        textbox_select_all(ps->focus_glob ? &ps->glob_box : &ps->query_box);
        return;
    }
    if (!ps->focus_glob && !g_npr_fld.focus_replace) {
        ps->focus_glob = 1;
        g_npr_fld.focus_replace = 0;
        textbox_select_all(&ps->glob_box);
    } else if (ps->focus_glob) {
        ps->focus_glob = 0;
        g_npr_fld.focus_replace = 1;
        textbox_select_all(&g_npr_fld.replace_box);
    } else {
        ps->focus_glob = 0;
        g_npr_fld.focus_replace = 0;
        textbox_select_all(&ps->query_box);
    }
}

static NoteTab *npr_find_open_tab_by_path(NoteApp *app, const char *path) {
    if (!app || !app->tabs || !path || !path[0]) return 0;
    for (i32 i = 0; i < app->tab_count; ++i) {
        NoteTab *t = &app->tabs[i];
        if (t->is_diff || t->is_virtual_doc || !t->path[0]) continue;
        if (npr_path_eq(t->path, path)) return t;
    }
    return 0;
}

i32 note_proj_replace_folder(NoteApp *app, Str replacement, f64 now_sec, i32 *out_files_changed) {
    if (out_files_changed) *out_files_changed = 0;
    if (!app || !app->v3_app) return 0;
    NoteProjSearch *ps = (NoteProjSearch *)((NoteAppV3State *)app->v3_app)->proj_search;
    if (!ps) return 0;

    Str q = textbox_str(&ps->query_box);
    if (q.len <= 0) return 0;

    b32 cs = ps->case_sens;
    b32 ww = ps->whole_word;
    b32 use_re = ps->regex;

    os_mutex_lock(ps->lock);
    b32 busy = ps->searching;
    i32 fcnt = (!busy && ps->files && ps->file_count > 0) ? ps->file_count : 0;
    char *paths = (fcnt > 0) ? (char *)os_mem_alloc((usize)fcnt * (usize)PATH_CAP) : 0;
    if (paths) {
        for (i32 i = 0; i < fcnt; ++i) {
            cstr_copy_cstr(paths + (isize)i * PATH_CAP, PATH_CAP, ps->files[i + 1].file_path);
        }
    }
    os_mutex_unlock(ps->lock);

    if (busy || fcnt <= 0 || !paths) {
        os_mem_free(paths);
        return 0;
    }

    BaseRegex re;
    mem_zero(&re, sizeof(re));
    if (use_re && !base_regex_compile(&re, q, !cs, 0, 0)) {
        os_mem_free(paths);
        note_app_set_status(app, "Invalid regular expression");
        return 0;
    }

    i32 total_matches = 0;
    i32 total_files = 0;
    for (i32 i = 0; i < fcnt; ++i) {
        const char *fpath = paths + (isize)i * PATH_CAP;
        if (!fpath[0]) continue;
        NoteTab *open_tab = npr_find_open_tab_by_path(app, fpath);
        if (open_tab) {
            b32 bad = 0;
            i32 n = npr_replace_open_tab(open_tab, q, replacement, cs, ww, use_re, now_sec, &bad);
            if (n > 0) {
                total_matches += n;
                total_files++;
            }
            continue;
        }
        u8 *fdata = 0;
        isize flen = 0;
        if (!os_fs_read_file(fpath, NPS_MAX_FILE_BYTES, &fdata, &flen) || !fdata || flen <= 0) {
            os_mem_free(fdata);
            continue;
        }
        u8 *out_bytes = 0;
        isize out_len = 0;
        i32 n = npr_replace_buf(fdata, flen, q, replacement, cs, ww,
                                use_re ? &re : 0, &out_bytes, &out_len);
        os_mem_free(fdata);
        if (n > 0 && out_bytes) {
            if (os_fs_write_file_atomic(fpath, out_bytes, out_len)) {
                total_matches += n;
                total_files++;
            }
        }
        os_mem_free(out_bytes);
    }

    if (use_re) base_regex_free(&re);
    os_mem_free(paths);

    app->find_query_hash = 0;
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
    note_app_set_status_fmt(app, "Replaced %d match%s across %d file%s",
                            total_matches, total_matches == 1 ? "" : "es",
                            total_files, total_files == 1 ? "" : "s");
    nps_start_scan(app, ps);
    if (out_files_changed) *out_files_changed = total_files;
    return total_matches;
}

static b32 npr_folder_handle_replace_input(NoteApp *app, NoteProjSearch *ps,
                                           const OS_Input *inp, b32 *out_redraw) {
    if (!npr_folder_is_replace_focused()) return 0;
    b32 submit = 0;
    if (textbox_handle_input(&g_npr_fld.replace_box, inp, &app->frame, &submit)) {
        if (out_redraw) *out_redraw = 1;
    }
    if (submit && ps->query_box.len > 0) {
        (void)note_proj_replace_folder(app, textbox_str(&g_npr_fld.replace_box),
                                       app->last_time_sec, 0);
        if (out_redraw) *out_redraw = 1;
    }
    return 1;
}

static void npr_draw_folder_replace_toggle(NoteUi *ui, NoteProjSearch *ps, Rect *io_row,
                                           i32 f12, i32 gap_s) {
    NoteApp *app = ui->app;
    f32 z = ui->f.scale;
    (void)rect_cut_left(io_row, gap_s);
    Str lbl = STR("Replace");
    Rect br = rect_cut_left(io_row, npr_btn_w(z, f12, lbl));
    if (br.w <= 0) return;
    UiBtnResult res = ui_button(&ui->f, br, lbl, f12, 1, g_npr_fld.replace_open,
                                g_npr_fld.replace_open, 0);
    if (res.hovered) {
        app->anchors.hit_tooltip = 1;
        note_set_hover_tooltip(app, STR("Toggle Replace in Folder"),
                               br.x + br.w / 2, br.y + br.h, 1, ui->now_sec);
    }
    if (res.clicked) {
        g_npr_fld.owner = ps;
        g_npr_fld.replace_open = !g_npr_fld.replace_open;
        if (g_npr_fld.replace_open) {
            ps->focus_glob = 0;
            g_npr_fld.focus_replace = 1;
            app->focus = FOCUS_SEARCH_PANEL;
            textbox_select_all(&g_npr_fld.replace_box);
        } else {
            g_npr_fld.focus_replace = 0;
        }
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
}

static void npr_draw_folder_replace_row(NoteUi *ui, NoteProjSearch *ps, Rect *io_rem,
                                        i32 hdr_h, i32 f12, i32 hit_cnt,
                                        b32 searching, b32 bad_re) {
    if (!g_npr_fld.replace_open || !ui || !ui->app) return;
    NoteApp *app = ui->app;
    b32 focused_click = 0;
    b32 can_rep = (ps->query_box.len > 0 && !searching && !bad_re && hit_cnt > 0) ? 1 : 0;
    b32 clicked = npr_draw_replace_bar_common(
        ui, io_rem, hdr_h, f12, &g_npr_fld.replace_box,
        STR("Replace with\xE2\x80\xA6"),
        app->focus == FOCUS_SEARCH_PANEL && g_npr_fld.focus_replace,
        can_rep, &focused_click);
    if (focused_click) {
        app->focus = FOCUS_SEARCH_PANEL;
        ps->focus_glob = 0;
        g_npr_fld.focus_replace = 1;
        app->anchors.textbox_clicked = 1;
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    if (clicked) {
        (void)note_proj_replace_folder(app, textbox_str(&g_npr_fld.replace_box),
                                       ui->now_sec, 0);
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
}

static b32 nps_jump_to_hit(NoteApp *app, const char *file_path, i64 byte_off, i32 match_len) {
    if (!app || !file_path || !file_path[0]) return 0;
    i32 tidx = note_app_open_path(app, file_path, 0);
    if (tidx < 0 || !app->tabs || tidx >= app->tab_count) return 0;
    NoteTab *tab = &app->tabs[tidx];
    if (tab->is_diff) return 0;
    i64 lo = i64_clamp(0, byte_off, tab->doc.total_bytes);
    i64 hi = i64_clamp(lo, lo + (i64)match_len, tab->doc.total_bytes);
    doc_move_cursor(&tab->doc, lo, 0);
    if (hi > lo) doc_move_cursor(&tab->doc, hi, 1);
    tab->preferred_x_px = IDX_NONE;
    note_app_center_cursor(app, tab);
    app->focus = FOCUS_EDITOR;
    note_app_sync_window_title(app);
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
    return 1;
}

#endif /* NOTE_PROJ_SEARCH_TYPES_READY */
