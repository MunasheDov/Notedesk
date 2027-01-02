#pragma once

/*
 * app/note_updater_sel.h — Selectable/Copyable Text for Updater Popover & Changelog Modal (Pure C11).
 * Included by app/note_updater_pop.h. Zero libc, zero OS headers.
 */

enum {
    NPOP_SEL_NONE       = 0,
    NPOP_SEL_STATUS     = 1,
    NPOP_SEL_CHANGELOG  = 2,
    NPOP_SEL_CLICK_WORD = 2,
    NPOP_SEL_CLICK_LINE = 3,
    NPOP_SEL_DBL_DIST   = 4,
    NPOP_SEL_CONT_PAD   = 5,
    NPOP_SEL_DRAG_MIN_S = 4,
    NPOP_SEL_DRAG_MAX_S = 28,
    NPOP_SEL_DRAG_DIV   = 4,
    NPOP_SEL_ROWS_CAP   = 4096,
    NPOP_SEL_FLAT_PAD   = 64,
    NUP_SPAN_PLAIN      = 0,
    NUP_SPAN_BOLD       = 1,
    NUP_SPAN_ITALIC     = 2,
    NUP_SPAN_CODE       = 3,
    NUP_SPAN_LINK       = 4,
    NUP_MAX_LINE_SPANS  = 64,
    NUP_CODE_PILL_PAD   = 2,
    NUP_MIN_BCODE_LEN   = 3,
    NUP_SUBHDR_PFX_LEN  = 4,
};

static const f64 NPOP_SEL_DBL_SEC = 0.45;

typedef struct {
    isize lo;
    isize hi;
    u8    kind;
} NupMdSpan;

typedef struct {
    i32          y;
    i32          h;
    i32          x;
    OS_FontStyle style;
    Str          text;
    isize        flat_start;
    isize        flat_end;
    isize        logical_lo;
    isize        logical_hi;
    const NupMdSpan *spans;
    i32              span_count;
    isize            seg_in_body;
} NoteUpdVisRow;

static OS_FontStyle nup_span_font(u8 kind, OS_FontStyle base_style) {
    if (kind == NUP_SPAN_BOLD) return OS_FONT_BOLD;
    if (kind == NUP_SPAN_ITALIC) return (base_style == OS_FONT_BOLD) ? OS_FONT_BOLD_ITALIC : OS_FONT_ITALIC;
    if (kind == NUP_SPAN_CODE) return OS_FONT_MONO;
    return base_style;
}

static isize nup_find_close_ch(Str s, isize start, u8 ch, i32 count) {
    for (isize i = start; i + (isize)count <= s.len; ++i) {
        b32 match = 1;
        for (i32 k = 0; k < count; ++k) {
            if (s.data[i + k] != ch) {
                match = 0;
                break;
            }
        }
        if (match && i > start && s.data[i - 1] != ' ') return i;
    }
    return IDX_NONE;
}

static Str nup_parse_md_inline(Arena *a, Str raw, NupMdSpan *spans, i32 span_cap, i32 *out_n) {
    if (out_n) *out_n = 0;
    if (raw.len <= 0) return STR_EMPTY;
    char *buf = arena_push_raw(a, char, raw.len + 1);
    if (!buf) return raw;
    isize out_len = 0;
    i32 sn = 0;
    for (isize p = 0; p < raw.len;) {
        u8 ch = raw.data[p];
        if (ch == '`' && p + 1 < raw.len) {
            isize ed = IDX_NONE;
            for (isize j = p + 1; j < raw.len; ++j) {
                if (raw.data[j] == '`') {
                    ed = j;
                    break;
                }
            }
            if (ed != IDX_NONE && ed > p + 1) {
                isize lo = out_len;
                isize n = ed - (p + 1);
                mem_copy(buf + out_len, raw.data + p + 1, (usize)n);
                out_len += n;
                if (spans && sn < span_cap) spans[sn++] = (NupMdSpan){ lo, out_len, NUP_SPAN_CODE };
                p = ed + 1;
                continue;
            }
        }
        if (ch == '*' && p + 1 < raw.len && raw.data[p + 1] == '*' && p + 2 < raw.len && raw.data[p + 2] != ' ') {
            isize ed = nup_find_close_ch(raw, p + 2, '*', 2);
            if (ed != IDX_NONE) {
                isize i0 = p + 2, i1 = ed;
                u8 kind = NUP_SPAN_BOLD;
                if (i1 - i0 >= NUP_MIN_BCODE_LEN && raw.data[i0] == '`' && raw.data[i1 - 1] == '`') {
                    kind = NUP_SPAN_CODE;
                    i0++;
                    i1--;
                }
                isize lo = out_len;
                isize n = i1 - i0;
                mem_copy(buf + out_len, raw.data + i0, (usize)n);
                out_len += n;
                if (spans && sn < span_cap) spans[sn++] = (NupMdSpan){ lo, out_len, kind };
                p = ed + 2;
                continue;
            }
        }
        if (ch == '*' && p + 1 < raw.len && raw.data[p + 1] != ' ' && raw.data[p + 1] != '*') {
            isize ed = nup_find_close_ch(raw, p + 1, '*', 1);
            if (ed != IDX_NONE) {
                isize lo = out_len;
                isize n = ed - (p + 1);
                mem_copy(buf + out_len, raw.data + p + 1, (usize)n);
                out_len += n;
                if (spans && sn < span_cap) spans[sn++] = (NupMdSpan){ lo, out_len, NUP_SPAN_ITALIC };
                p = ed + 1;
                continue;
            }
        }
        if (ch == '[' && p + 2 < raw.len) {
            isize rb = IDX_NONE;
            for (isize j = p + 1; j < raw.len; ++j) {
                if (raw.data[j] == ']') {
                    rb = j;
                    break;
                }
            }
            if (rb != IDX_NONE && rb > p + 1 && rb + 2 < raw.len && raw.data[rb + 1] == '(') {
                isize rp = IDX_NONE;
                for (isize j = rb + 2; j < raw.len; ++j) {
                    if (raw.data[j] == ')') {
                        rp = j;
                        break;
                    }
                }
                if (rp != IDX_NONE) {
                    isize lo = out_len;
                    isize n = rb - (p + 1);
                    mem_copy(buf + out_len, raw.data + p + 1, (usize)n);
                    out_len += n;
                    if (spans && sn < span_cap) spans[sn++] = (NupMdSpan){ lo, out_len, NUP_SPAN_LINK };
                    p = rp + 1;
                    continue;
                }
            }
        }
        buf[out_len++] = (char)ch;
        p++;
    }
    buf[out_len] = 0;
    if (out_n) *out_n = sn;
    return str_make((const u8 *)buf, out_len);
}

static i32 nup_styled_text_x(Str seg, isize seg_in_body, const NupMdSpan *spans, i32 span_count,
                             OS_FontStyle base_style, i32 f12, isize target_rel) {
    if (target_rel <= 0 || seg.len <= 0) return 0;
    if (target_rel > seg.len) target_rel = seg.len;
    if (!spans || span_count <= 0) {
        return os_text_width(base_style, f12, str_slice(seg, 0, target_rel));
    }
    i32 x = 0;
    isize cur = 0;
    for (i32 si = 0; si < span_count && cur < target_rel; ++si) {
        isize slo = spans[si].lo - seg_in_body;
        isize shi = spans[si].hi - seg_in_body;
        if (shi <= cur) continue;
        if (slo >= target_rel) break;
        if (slo > cur) {
            x += os_text_width(base_style, f12, str_slice(seg, cur, slo));
            cur = slo;
        }
        isize end = (shi < target_rel) ? shi : target_rel;
        if (end > cur) {
            OS_FontStyle st = nup_span_font(spans[si].kind, base_style);
            x += os_text_width(st, f12, str_slice(seg, cur, end));
            cur = end;
        }
    }
    if (cur < target_rel) x += os_text_width(base_style, f12, str_slice(seg, cur, target_rel));
    return x;
}

static isize nup_styled_pos_from_x(Str seg, isize seg_in_body, const NupMdSpan *spans, i32 span_count,
                                   OS_FontStyle base_style, i32 f12, i32 local_x) {
    if (local_x <= 0 || seg.len <= 0) return 0;
    if (!spans || span_count <= 0) return textbox_pos_from_x_style(seg, local_x, base_style, f12);
    i32 x = 0;
    isize cur = 0;
    for (i32 si = 0; si < span_count && cur < seg.len; ++si) {
        isize slo = spans[si].lo - seg_in_body;
        isize shi = spans[si].hi - seg_in_body;
        if (shi <= cur) continue;
        if (slo >= seg.len) break;
        if (slo > cur) {
            Str r = str_slice(seg, cur, slo);
            i32 rw = os_text_width(base_style, f12, r);
            if (local_x < x + rw) return cur + textbox_pos_from_x_style(r, local_x - x, base_style, f12);
            x += rw;
            cur = slo;
        }
        isize end = (shi < seg.len) ? shi : seg.len;
        if (end > cur) {
            OS_FontStyle st = nup_span_font(spans[si].kind, base_style);
            Str r = str_slice(seg, cur, end);
            i32 rw = os_text_width(st, f12, r);
            if (local_x < x + rw) return cur + textbox_pos_from_x_style(r, local_x - x, st, f12);
            x += rw;
            cur = end;
        }
    }
    if (cur < seg.len) {
        Str r = str_slice(seg, cur, seg.len);
        return cur + textbox_pos_from_x_style(r, local_x - x, base_style, f12);
    }
    return seg.len;
}

static void nup_draw_styled_seg(SwCanvas *c, const ThemePalette *th, Str seg, isize seg_in_body,
                                const NupMdSpan *spans, i32 span_count, OS_FontStyle base_style,
                                i32 f12, i32 lh, i32 tx, i32 dy, Color base_col,
                                isize sel_rel_lo, isize sel_rel_hi) {
    if (seg.len <= 0) return;
    if (!spans || span_count <= 0) {
        draw_text(c, base_style, f12, tx, dy, seg, base_col);
        return;
    }
    i32 x = tx;
    isize cur = 0;
    for (i32 si = 0; si < span_count && cur < seg.len; ++si) {
        isize slo = spans[si].lo - seg_in_body;
        isize shi = spans[si].hi - seg_in_body;
        if (shi <= cur) continue;
        if (slo >= seg.len) break;
        if (slo > cur) {
            x += draw_text(c, base_style, f12, x, dy, str_slice(seg, cur, slo), base_col);
            cur = slo;
        }
        isize end = (shi < seg.len) ? shi : seg.len;
        if (end > cur) {
            Str piece = str_slice(seg, cur, end);
            u8 k = spans[si].kind;
            OS_FontStyle st = nup_span_font(k, base_style);
            i32 pw = os_text_width(st, f12, piece);
            if (k == NUP_SPAN_CODE && th) {
                draw_rect_fill(c, rect_make(x - 1, dy, pw + NUP_CODE_PILL_PAD, lh), th->hover_bg);
                isize ov0 = (cur > sel_rel_lo) ? cur : sel_rel_lo;
                isize ov1 = (end < sel_rel_hi) ? end : sel_rel_hi;
                if (ov1 > ov0) {
                    i32 sx0 = (ov0 == cur) ? (x - 1) : (x + os_text_width(st, f12, str_slice(seg, cur, ov0)));
                    i32 sx1 = (ov1 == end)
                                  ? (x + pw + NUP_CODE_PILL_PAD - 1)
                                  : (x + os_text_width(st, f12, str_slice(seg, cur, ov1)));
                    if (sx1 > sx0) draw_rect_fill(c, rect_make(sx0, dy, sx1 - sx0, lh), th->sel_bg);
                }
            }
            Color col = (k == NUP_SPAN_LINK && th) ? th->accent_bg : base_col;
            (void)draw_text(c, st, f12, x, dy, piece, col);
            if (k == NUP_SPAN_LINK && th) {
                draw_rect_fill(c, rect_make(x, dy + lh - 1, pw, 1), th->accent_bg);
            }
            x += pw;
            cur = end;
        }
    }
    if (cur < seg.len) draw_text(c, base_style, f12, x, dy, str_slice(seg, cur, seg.len), base_col);
}

static void note_updater_sel_clear(NoteApp *app) {
    NoteAppV3State *v3 = app ? (NoteAppV3State *)app->v3_app : 0;
    if (!v3) return;
    v3->pop_sel_target = NPOP_SEL_NONE;
    v3->pop_sel_hash = 0;
    v3->pop_sel_anchor = 0;
    v3->pop_sel_cursor = 0;
    v3->pop_sel_dragging = 0;
    v3->pop_sel_clicks = 0;
    v3->pop_sel_anchor_lo = 0;
    v3->pop_sel_anchor_hi = 0;
    v3->pop_sel_status_scroll_x = 0;
}

static void nup_sel_validate(NoteAppV3State *v3, u8 target, u64 hash, isize max_len) {
    if (!v3 || v3->pop_sel_target != target) return;
    if (v3->pop_sel_hash != hash) {
        v3->pop_sel_target = NPOP_SEL_NONE;
        v3->pop_sel_hash = 0;
        v3->pop_sel_anchor = 0;
        v3->pop_sel_cursor = 0;
        v3->pop_sel_dragging = 0;
        v3->pop_sel_status_scroll_x = 0;
        return;
    }
    if (v3->pop_sel_anchor < 0) v3->pop_sel_anchor = 0;
    if (v3->pop_sel_anchor > max_len) v3->pop_sel_anchor = max_len;
    if (v3->pop_sel_cursor < 0) v3->pop_sel_cursor = 0;
    if (v3->pop_sel_cursor > max_len) v3->pop_sel_cursor = max_len;
}

static b32 nup_sel_range(const NoteAppV3State *v3, u8 target, u64 hash, isize max_len,
                         isize *out_lo, isize *out_hi) {
    if (!v3 || v3->pop_sel_target != target || v3->pop_sel_hash != hash) return 0;
    isize a = v3->pop_sel_anchor;
    isize b = v3->pop_sel_cursor;
    if (a == b) return 0;
    isize lo = (a < b) ? a : b;
    isize hi = (a < b) ? b : a;
    if (lo < 0) lo = 0;
    if (hi > max_len) hi = max_len;
    if (hi <= lo) return 0;
    if (out_lo) *out_lo = lo;
    if (out_hi) *out_hi = hi;
    return 1;
}

static Str note_updater_status_text(const NoteApp *app, Arena *a, const ThemePalette *th,
                                    Color *out_col, b32 *out_bold) {
    Str st_txt = STR("Idle");
    Color st_col = th ? th->muted_text : rgba(0, 0, 0, 0);
    b32 st_bold = 0;
    if (app) {
        switch (app->updater.stage) {
            case UPD_STAGE_CHECKING:
                st_txt = STR("Checking for updates\xE2\x80\xA6");
                break;
            case UPD_STAGE_UP_TO_DATE:
                st_txt = STR("Up to date");
                if (th) st_col = th->success_fg;
                break;
            case UPD_STAGE_AVAILABLE: {
                const char *ver_tag = app->updater.sig_verified ? " \xC2\xB7 Verified" : "";
                if (app->updater.delta_available && app->updater.delta_size > 0) {
                    i64 kb = (app->updater.delta_size + POP_BYTES_PER_KB - 1) / POP_BYTES_PER_KB;
                    if (kb < 1) kb = 1;
                    st_txt = str_fmt(a, "v%s available (%lld KB delta)%s",
                                     app->updater.available_version, kb, ver_tag);
                } else if (app->updater.expected_size > 0) {
                    i64 kb = (app->updater.expected_size + POP_BYTES_PER_KB - 1) / POP_BYTES_PER_KB;
                    if (kb < 1) kb = 1;
                    st_txt = str_fmt(a, "v%s available (%lld KB)%s",
                                     app->updater.available_version, kb, ver_tag);
                } else {
                    st_txt = str_fmt(a, "v%s available%s", app->updater.available_version, ver_tag);
                }
                if (th) st_col = th->success_fg;
                st_bold = 1;
                break;
            }
            case UPD_STAGE_DOWNLOADING:
                st_txt = STR("Downloading update\xE2\x80\xA6");
                break;
            case UPD_STAGE_READY_RESTART:
                st_txt = app->updater.used_delta ? STR("Ready (delta applied) \xE2\x80\x94 Restart to apply")
                                                 : STR("Ready \xE2\x80\x94 Restart to apply");
                if (th) st_col = th->success_fg;
                st_bold = 1;
                break;
            case UPD_STAGE_ERROR:
                st_txt = app->updater.error[0] ? str_from_cstr(app->updater.error) : STR("Update error");
                if (th) st_col = th->danger_fg;
                break;
            default:
                break;
        }
    }
    if (out_col) *out_col = st_col;
    if (out_bold) *out_bold = st_bold;
    return st_txt;
}

static Str note_updater_active_changelog_raw(const NoteApp *app, Str *out_fallback) {
    Str cl = STR_EMPTY;
    Str fb = STR_EMPTY;
    if (app) {
        cl = str_from_cstr(app->updater.changelog);
        if (cl.len <= 0) cl = note_bundled_changelog();
        if (app->popover == POP_UPDATER) {
            fb = (app->updater.stage == UPD_STAGE_CHECKING)
                     ? STR("Checking for release notes\xE2\x80\xA6")
                     : (app->updater.notes[0] ? str_from_cstr(app->updater.notes)
                                              : STR("No changelog available."));
        }
    }
    if (out_fallback) *out_fallback = fb;
    return cl;
}

static b32 upd_changelog_next_line(Str *io_rem, Str *out_line) {
    while (io_rem->len > 0) {
        Cut ln = str_cut(*io_rem, '\n');
        *io_rem = ln.ok ? ln.tail : STR_EMPTY;
        Str raw = ln.head;
        if (raw.len > 0 && raw.data[raw.len - 1] == '\r') raw.len--;
        Str line = str_trim(raw);
        if (line.len == 0) continue;
        if (line.len >= 2 && line.data[0] == '#' && line.data[1] == ' ') continue;
        *out_line = line;
        return 1;
    }
    *out_line = STR_EMPTY;
    return 0;
}

static Str upd_changelog_strip_prefix(Str line, b32 *out_subhdr, b32 *out_bullet) {
    b32 is_subhdr = (line.len >= NUP_SUBHDR_PFX_LEN && line.data[0] == '#' && line.data[1] == '#' &&
                     line.data[2] == '#' && line.data[NUP_SUBHDR_PFX_LEN - 1] == ' ');
    b32 is_bullet = (!is_subhdr && line.len >= 2 &&
                     (line.data[0] == '-' || line.data[0] == '*') && line.data[1] == ' ');
    if (out_subhdr) *out_subhdr = is_subhdr;
    if (out_bullet) *out_bullet = is_bullet;
    return is_subhdr ? str_trim(str_slice(line, NUP_SUBHDR_PFX_LEN, line.len))
                     : (is_bullet ? str_trim(str_slice(line, 2, line.len)) : line);
}

/* Builds normalized plain text matching note_updater_changelog_layout byte-for-byte. */
static Str note_updater_changelog_flat(Arena *a, Str cl, Str empty_fallback) {
    if (cl.len <= 0) return empty_fallback;
    isize cap = cl.len * 2 + NPOP_SEL_FLAT_PAD;
    char *buf = arena_push_raw(a, char, cap);
    if (!buf) return STR_EMPTY;
    StrBuf sb = sb_from_buf(buf, cap);
    Str rem = cl;
    Str line = STR_EMPTY;
    while (upd_changelog_next_line(&rem, &line)) {
        char ver_buf[UPD_VER_CAP] = {0};
        Str hdr_lbl = STR_EMPTY;
        if (upd_changelog_parse_header(line, ver_buf, &hdr_lbl)) {
            if (sb.len > 0) sb_str(&sb, STR("\n\n"));
            sb_str(&sb, hdr_lbl);
            continue;
        }
        b32 is_subhdr = 0;
        b32 is_bullet = 0;
        Str raw_body = upd_changelog_strip_prefix(line, &is_subhdr, &is_bullet);
        Str body = nup_parse_md_inline(a, raw_body, 0, 0, 0);
        if (sb.len > 0) sb_char(&sb, '\n');
        if (is_bullet) sb_str(&sb, STR("- "));
        sb_str(&sb, body);
    }
    return str_make(sb.buf, sb.len);
}

static void nup_sel_begin_press(NoteApp *app, NoteAppV3State *v3, u8 target, u64 hash, Str flat,
                                isize hit_off, isize line_lo, isize line_hi,
                                i32 mx, i32 my, b32 shift, f64 now_sec) {
    if (app && (app->focus == FOCUS_UPDATER_URL || app->focus == FOCUS_UPDATER_FALLBACK)) {
        app->focus = FOCUS_EDITOR;
    }
    b32 same_target = (v3->pop_sel_target == target && v3->pop_sel_hash == hash);
    if (shift && same_target) {
        v3->pop_sel_cursor = hit_off;
        v3->pop_sel_clicks = 1;
        v3->pop_sel_dragging = 1;
        v3->pop_sel_click_t = now_sec;
        v3->pop_sel_click_x = mx;
        v3->pop_sel_click_y = my;
        return;
    }
    b32 same_spot = (i32_abs(mx - v3->pop_sel_click_x) <= NPOP_SEL_DBL_DIST &&
                     i32_abs(my - v3->pop_sel_click_y) <= NPOP_SEL_DBL_DIST);
    if (same_target && v3->pop_sel_clicks > 0 && same_spot &&
        (now_sec - v3->pop_sel_click_t) >= 0.0 && (now_sec - v3->pop_sel_click_t) <= NPOP_SEL_DBL_SEC) {
        v3->pop_sel_clicks = (v3->pop_sel_clicks >= NPOP_SEL_CLICK_LINE) ? 1 : (v3->pop_sel_clicks + 1);
    } else {
        v3->pop_sel_clicks = 1;
    }
    v3->pop_sel_target = target;
    v3->pop_sel_hash = hash;
    v3->pop_sel_click_t = now_sec;
    v3->pop_sel_click_x = mx;
    v3->pop_sel_click_y = my;
    v3->pop_sel_dragging = 1;

    if (v3->pop_sel_clicks == NPOP_SEL_CLICK_WORD) {
        isize w0 = hit_off, w1 = hit_off;
        str_expand_word_at(flat, hit_off, &w0, &w1);
        v3->pop_sel_anchor_lo = w0;
        v3->pop_sel_anchor_hi = w1;
        v3->pop_sel_anchor = w0;
        v3->pop_sel_cursor = w1;
    } else if (v3->pop_sel_clicks >= NPOP_SEL_CLICK_LINE) {
        v3->pop_sel_anchor_lo = line_lo;
        v3->pop_sel_anchor_hi = line_hi;
        v3->pop_sel_anchor = line_lo;
        v3->pop_sel_cursor = line_hi;
    } else {
        v3->pop_sel_anchor_lo = hit_off;
        v3->pop_sel_anchor_hi = hit_off;
        v3->pop_sel_anchor = hit_off;
        v3->pop_sel_cursor = hit_off;
    }
}

static b32 nup_sel_update_drag(NoteAppV3State *v3, Str flat, isize drag_off,
                               isize line_lo, isize line_hi) {
    isize new_anc = v3->pop_sel_anchor;
    isize new_cur = drag_off;
    if (v3->pop_sel_clicks == NPOP_SEL_CLICK_WORD) {
        isize w0 = drag_off, w1 = drag_off;
        str_expand_word_at(flat, drag_off, &w0, &w1);
        if (w0 < v3->pop_sel_anchor_lo) {
            new_anc = v3->pop_sel_anchor_hi;
            new_cur = w0;
        } else if (w1 > v3->pop_sel_anchor_hi) {
            new_anc = v3->pop_sel_anchor_lo;
            new_cur = w1;
        } else {
            new_anc = v3->pop_sel_anchor_lo;
            new_cur = v3->pop_sel_anchor_hi;
        }
    } else if (v3->pop_sel_clicks >= NPOP_SEL_CLICK_LINE) {
        if (line_lo < v3->pop_sel_anchor_lo) {
            new_anc = v3->pop_sel_anchor_hi;
            new_cur = line_lo;
        } else if (line_hi > v3->pop_sel_anchor_hi) {
            new_anc = v3->pop_sel_anchor_lo;
            new_cur = line_hi;
        } else {
            new_anc = v3->pop_sel_anchor_lo;
            new_cur = v3->pop_sel_anchor_hi;
        }
    }
    if (new_anc != v3->pop_sel_anchor || new_cur != v3->pop_sel_cursor) {
        v3->pop_sel_anchor = new_anc;
        v3->pop_sel_cursor = new_cur;
        return 1;
    }
    return 0;
}

static isize nup_hit_rows(const NoteUpdVisRow *rows, i32 row_count, isize flat_len,
                          Rect inner, i32 scroll_px, i32 mx, i32 my, i32 f12,
                          isize *out_line_lo, isize *out_line_hi) {
    if (!rows || row_count <= 0) {
        if (out_line_lo) *out_line_lo = 0;
        if (out_line_hi) *out_line_hi = flat_len;
        return 0;
    }
    i32 cy = my - inner.y + scroll_px;
    if (cy < rows[0].y) {
        if (out_line_lo) *out_line_lo = rows[0].logical_lo;
        if (out_line_hi) *out_line_hi = rows[0].logical_hi;
        return 0;
    }
    const NoteUpdVisRow *last = &rows[row_count - 1];
    if (cy >= last->y + last->h) {
        if (out_line_lo) *out_line_lo = last->logical_lo;
        if (out_line_hi) *out_line_hi = last->logical_hi;
        return flat_len;
    }
    i32 best = row_count - 1;
    for (i32 i = 0; i < row_count; ++i) {
        if (cy < rows[i].y + rows[i].h) {
            best = i;
            if (cy < rows[i].y && i > 0) {
                i32 d_prev = cy - (rows[i - 1].y + rows[i - 1].h);
                i32 d_cur = rows[i].y - cy;
                if (d_prev <= d_cur) best = i - 1;
            }
            break;
        }
    }
    const NoteUpdVisRow *r = &rows[best];
    if (out_line_lo) *out_line_lo = r->logical_lo;
    if (out_line_hi) *out_line_hi = r->logical_hi;
    isize rel = nup_styled_pos_from_x(r->text, r->seg_in_body, r->spans, r->span_count, r->style, f12, mx - r->x);
    return r->flat_start + rel;
}

static void note_updater_draw_status_selectable(NoteUi *ui, UiFrame *puf, Rect st_r,
                                                Str st_txt, Color st_col, b32 st_bold, i32 f12) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    OS_FontStyle style = st_bold ? OS_FONT_BOLD : OS_FONT_REGULAR;
    u64 hash = hash64_str(st_txt);
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (v3) nup_sel_validate(v3, NPOP_SEL_STATUS, hash, st_txt.len);

    b32 hot = note_editor_canvas_begin(c, inp, puf->allow_input, st_r);
    if (hot && puf->cursor) *puf->cursor = OS_CURSOR_IBEAM;

    i32 full_w = os_text_width(style, f12, st_txt);
    i32 max_sx = i32_max(0, full_w - st_r.w);
    if (v3 && v3->pop_sel_target == NPOP_SEL_STATUS) {
        v3->pop_sel_status_scroll_x = i32_clamp(0, v3->pop_sel_status_scroll_x, max_sx);
    }
    if (hot && inp->btn_pressed[OS_MBTN_LEFT] && v3 && st_txt.len > 0) {
        i32 sx = (v3->pop_sel_target == NPOP_SEL_STATUS) ? v3->pop_sel_status_scroll_x : 0;
        isize hit = textbox_pos_from_x_style(st_txt, inp->mouse_x - st_r.x + sx, style, f12);
        b32 shift = (inp->mods & OS_MOD_SHIFT) != 0u;
        nup_sel_begin_press(app, v3, NPOP_SEL_STATUS, hash, st_txt, hit, 0, st_txt.len,
                            inp->mouse_x, inp->mouse_y, shift, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
    if (v3 && v3->pop_sel_target == NPOP_SEL_STATUS && v3->pop_sel_dragging) {
        if (!inp->btn_down[OS_MBTN_LEFT]) {
            v3->pop_sel_dragging = 0;
        } else {
            if (inp->mouse_x < st_r.x && v3->pop_sel_status_scroll_x > 0) {
                i32 step = i32_clamp(NPOP_SEL_DRAG_MIN_S, (st_r.x - inp->mouse_x) / NPOP_SEL_DRAG_DIV, NPOP_SEL_DRAG_MAX_S);
                v3->pop_sel_status_scroll_x = i32_max(0, v3->pop_sel_status_scroll_x - step);
                *ui->f.needs_redraw = 1;
            } else if (inp->mouse_x > st_r.x + st_r.w && v3->pop_sel_status_scroll_x < max_sx) {
                i32 step = i32_clamp(NPOP_SEL_DRAG_MIN_S, (inp->mouse_x - (st_r.x + st_r.w)) / NPOP_SEL_DRAG_DIV, NPOP_SEL_DRAG_MAX_S);
                v3->pop_sel_status_scroll_x = i32_min(max_sx, v3->pop_sel_status_scroll_x + step);
                *ui->f.needs_redraw = 1;
            }
            isize dpos = textbox_pos_from_x_style(st_txt, inp->mouse_x - st_r.x + v3->pop_sel_status_scroll_x, style, f12);
            if (nup_sel_update_drag(v3, st_txt, dpos, 0, st_txt.len)) *ui->f.needs_redraw = 1;
        }
    }

    OS_FontMetrics fm = os_font_metrics(style, f12);
    isize slo = 0, shi = 0;
    b32 has_sel = nup_sel_range(v3, NPOP_SEL_STATUS, hash, st_txt.len, &slo, &shi);
    b32 active_st = (v3 && v3->pop_sel_target == NPOP_SEL_STATUS && (has_sel || v3->pop_sel_status_scroll_x > 0));
    canvas_push_clip(c, st_r);
    if (active_st) {
        i32 tx = st_r.x - v3->pop_sel_status_scroll_x;
        if (has_sel) {
            i32 x0 = tx + os_text_width(style, f12, str_slice(st_txt, 0, slo));
            i32 x1 = tx + os_text_width(style, f12, str_slice(st_txt, 0, shi));
            if (x1 > x0) draw_rect_fill(c, rect_make(x0, st_r.y, x1 - x0, fm.line_height), th->sel_bg);
        }
        draw_text(c, style, f12, tx, st_r.y, st_txt, st_col);
    } else {
        Str st_fit = note_pop_ellipsize(&app->frame, style, f12, st_txt, st_r.w);
        draw_text(c, style, f12, st_r.x, st_r.y, st_fit, st_col);
    }
    canvas_pop_clip(c);
    note_editor_canvas_end(c);
}

static b32 note_updater_has_selection(const NoteApp *app) {
    const NoteAppV3State *v3 = note_app_v3_get(app);
    return (v3 && v3->pop_sel_target != NPOP_SEL_NONE && v3->pop_sel_anchor != v3->pop_sel_cursor) ? 1 : 0;
}

static b32 note_updater_copy_text(NoteApp *app, b32 allow_fallback_all) {
    if (!app) return 0;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    Str copied = STR_EMPTY;
    Str st_txt = (app->popover == POP_UPDATER) ? note_updater_status_text(app, &app->frame, 0, 0, 0) : STR_EMPTY;
    Str fb = STR_EMPTY;
    Str cl = note_updater_active_changelog_raw(app, &fb);
    Str cl_flat = note_updater_changelog_flat(&app->frame, cl, fb);

    isize lo = 0, hi = 0;
    if (v3 && st_txt.len > 0 && nup_sel_range(v3, NPOP_SEL_STATUS, hash64_str(st_txt), st_txt.len, &lo, &hi)) {
        copied = str_slice(st_txt, lo, hi);
    } else if (v3 && cl_flat.len > 0 && nup_sel_range(v3, NPOP_SEL_CHANGELOG, hash64_str(cl_flat), cl_flat.len, &lo, &hi)) {
        copied = str_slice(cl_flat, lo, hi);
    } else if (app->popover == POP_UPDATER && app->updater.stage == UPD_STAGE_ERROR && app->updater.error[0]) {
        copied = str_from_cstr(app->updater.error);
    } else if (allow_fallback_all) {
        copied = (cl_flat.len > 0) ? cl_flat : st_txt;
    }
    if (copied.len <= 0) return 0;
    os_clipboard_set(copied);
    note_app_set_status_fmt(app, "Copied %lld chars", (i64)copied.len);
    return 1;
}

static b32 note_updater_select_all(NoteApp *app) {
    if (!app) return 0;
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (!v3) return 0;
    if (app->popover == POP_UPDATER && v3->pop_sel_target == NPOP_SEL_STATUS) {
        Str st_txt = note_updater_status_text(app, &app->frame, 0, 0, 0);
        if (st_txt.len <= 0) return 0;
        v3->pop_sel_hash = hash64_str(st_txt);
        v3->pop_sel_anchor = 0;
        v3->pop_sel_cursor = st_txt.len;
        v3->pop_sel_dragging = 0;
        return 1;
    }
    Str fb = STR_EMPTY;
    Str cl = note_updater_active_changelog_raw(app, &fb);
    Str cl_flat = note_updater_changelog_flat(&app->frame, cl, fb);
    if (cl_flat.len <= 0) return 0;
    v3->pop_sel_target = NPOP_SEL_CHANGELOG;
    v3->pop_sel_hash = hash64_str(cl_flat);
    v3->pop_sel_anchor = 0;
    v3->pop_sel_cursor = cl_flat.len;
    v3->pop_sel_dragging = 0;
    return 1;
}

static b32 note_updater_handle_keys(NoteApp *app, const OS_Input *inp, b32 *out_redraw) {
    if (!app || !inp || inp->key_count <= 0) return 0;
    if (app->popover != POP_UPDATER && app->popover != POP_CHANGELOG) return 0;
    if (app->focus == FOCUS_UPDATER_URL || app->focus == FOCUS_UPDATER_FALLBACK) return 0;
    b32 consumed = 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 ctrl = ((m & OS_MOD_CTRL) != 0u && (m & OS_MOD_ALT) == 0u);
        if (ctrl && k == OS_KEY_C) {
            if (note_updater_copy_text(app, 0) && out_redraw) *out_redraw = 1;
            consumed = 1;
        } else if (ctrl && k == OS_KEY_A) {
            if (note_updater_select_all(app) && out_redraw) *out_redraw = 1;
            consumed = 1;
        }
    }
    return consumed;
}
