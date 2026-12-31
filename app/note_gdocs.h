#pragma once

/*
 * app/note_gdocs.h — Google Docs Power-User Workflow Wins (Pure C11).
 *
 * Included by app/note_popovers.c after app/note_pop_hdr.h.
 * Implements Clear Formatting (Ctrl+\), Paint Format Copy/Apply (Ctrl+Alt+C/V),
 * Paste Plain Text (Ctrl+Shift+V), Live Word Count toggle (Ctrl+Shift+C),
 * Insert Link Modal (Ctrl+K, POP_LINK), Margin Comment Modal (Ctrl+Alt+M, POP_COMMENT),
 * and GDocs popover keyboard dispatch.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, zero verify-ui violations.
 */

#include "app/note_ui.h"

b32 note_history_handle_keys(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw);

enum {
    GD_FMT_BOLD         = 1u << 0,
    GD_FMT_ITALIC       = 1u << 1,
    GD_FMT_UNDERLINE    = 1u << 2,
    GD_FMT_STRIKE       = 1u << 3,
    GD_FMT_HIGHLIGHT    = 1u << 4,
    GD_FMT_CODE         = 1u << 5,
    GD_FMT_H1           = 1u << 6,
    GD_FMT_H2           = 1u << 7,
    GD_FMT_H3           = 1u << 8,
    GD_FMT_NORMAL       = 1u << 9,
    GD_FMT_BULLET       = 1u << 14,
    GD_FMT_NUMBERED     = 1u << 15,
    GD_FMT_CHECKBOX     = 1u << 16,
    GD_FMT_QUOTE        = 1u << 17,

    GD_MAX_OP_BYTES     = 256 * 1024,
    GD_WRAP_EXTRA_LINE  = 48,
    GD_MAX_HEAD_IND     = 3,
    GD_MAX_HEAD_LVL     = 6,
    GD_H3_LVL           = 3,
    GD_MAX_ORD_DIGS     = 6,
    GD_CHK_LEN          = 3,
    GD_U_OPEN_LEN       = 3,
    GD_U_CLOSE_LEN      = 4,
    GD_UTF8_3B_LEAD     = 0xE2u,
    GD_UTF8_2B_NBSP_B0  = 0xC2u,
    GD_UTF8_2B_NBSP_B1  = 0xA0u,
    GD_UTF8_BOM_B0      = 0xEFu,
    GD_UTF8_BOM_B1      = 0xBBu,
    GD_UTF8_BOM_B2      = 0xBFu,
    GD_UTF8_PUNCT_B1    = 0x80u,
    GD_UTF8_ZWSP_B2     = 0x8Bu,
    GD_UTF8_NDASH_B2    = 0x93u,
    GD_UTF8_MDASH_B2    = 0x94u,
    GD_UTF8_LSQ_B2      = 0x98u,
    GD_UTF8_RSQ_B2      = 0x99u,
    GD_UTF8_LDQ_B2      = 0x9Cu,
    GD_UTF8_RDQ_B2      = 0x9Du,
    GD_UTF8_3B_LEN      = 3,
    GD_ENTITY_MAX_LEN   = 10,

    GD_MODAL_SCRIM_A    = 110,
    GD_MODAL_SHAD_LAY   = 3,
    GD_MODAL_SHAD_A     = 52,
    GD_MODAL_CLAMP_M    = 6,
    GD_MODAL_EDGE_PAD   = 12,
    GD_LINK_MIN_W       = 320,
    GD_LINK_MIN_H       = 156,
    GD_CMT_MIN_W        = 320,
    GD_CMT_MIN_H        = 130,
    GD_PAD_MIN          = 10,
    GD_GAP_MIN          = 6,
    GD_TB_MIN_H         = 22,
    GD_BTN_MIN_H        = 22,
    GD_BTN_PAD_MIN      = 10,
};

static const f32 GD_LINK_W_DP    = 430.0f;
static const f32 GD_CMT_W_DP     = 430.0f;
static const f32 GD_PAD_DP       = 14.0f;
static const f32 GD_GAP_DP       = 8.0f;
static const f32 GD_SMALL_GAP_DP = 4.0f;
static const f32 GD_TB_H_DP      = 26.0f;
static const f32 GD_BTN_H_DP     = 26.0f;
static const f32 GD_BTN_PAD_DP   = 14.0f;

/* ---- Markdown Format Detection & Atomic Strip/Apply Helpers ---- */

static b32 gdocs_pos_in_pair(Str line, isize pos, Str open, Str close) {
    if (line.len < open.len + close.len) return 0;
    b32 single_star = (open.len == 1 && open.data[0] == '*' && close.len == 1 && close.data[0] == '*');
    isize p = 0;
    b32 in_span = 0;
    isize span_s = 0;
    while (p < line.len) {
        if (line.data[p] == '\\' && p + 1 < line.len) {
            p += 2;
            continue;
        }
        if (!in_span) {
            if (p + open.len <= line.len && str_eq_nocase(str_slice(line, p, p + open.len), open)) {
                if (single_star && p + 1 < line.len && line.data[p + 1] == '*') {
                    p += 2;
                    continue;
                }
                in_span = 1;
                span_s = p;
                p += open.len;
                continue;
            }
        } else if (p + close.len <= line.len && str_eq_nocase(str_slice(line, p, p + close.len), close)) {
            if (single_star && p + 1 < line.len && line.data[p + 1] == '*') {
                p += 2;
                continue;
            }
            isize span_e = p + close.len;
            if (pos >= span_s && pos <= span_e) return 1;
            in_span = 0;
            p = span_e;
            continue;
        }
        p++;
    }
    return 0;
}

static isize gdocs_block_prefix_end(Str line, u32 *out_blk_flag) {
    isize ind = 0;
    while (ind < line.len && (line.data[ind] == ' ' || line.data[ind] == '\t')) ind++;
    if (out_blk_flag) *out_blk_flag = 0u;
    if (ind >= line.len) return 0;

    if (ind <= GD_MAX_HEAD_IND && line.data[ind] == '#') {
        isize hp = ind;
        while (hp < line.len && line.data[hp] == '#' && hp - ind < GD_MAX_HEAD_LVL) hp++;
        i32 lvl = (i32)(hp - ind);
        if (lvl > 0 && (hp == line.len || line.data[hp] == ' ' || line.data[hp] == '\t')) {
            while (hp < line.len && (line.data[hp] == ' ' || line.data[hp] == '\t')) hp++;
            if (out_blk_flag) {
                if (lvl == 1) *out_blk_flag = GD_FMT_H1;
                else if (lvl == 2) *out_blk_flag = GD_FMT_H2;
                else if (lvl == GD_H3_LVL) *out_blk_flag = GD_FMT_H3;
            }
            return hp;
        }
    }
    if (line.data[ind] == '>') {
        isize qp = ind + 1;
        if (qp < line.len && line.data[qp] == ' ') qp++;
        if (out_blk_flag) *out_blk_flag = GD_FMT_QUOTE;
        return qp;
    }
    if (ind + 1 < line.len && (line.data[ind] == '-' || line.data[ind] == '*' || line.data[ind] == '+') &&
        (line.data[ind + 1] == ' ' || line.data[ind + 1] == '\t')) {
        isize ap = ind + 2;
        if (ap + GD_CHK_LEN <= line.len && line.data[ap] == '[' && line.data[ap + 2] == ']' &&
            (line.data[ap + 1] == ' ' || line.data[ap + 1] == 'x' || line.data[ap + 1] == 'X')) {
            isize cp = ap + GD_CHK_LEN;
            if (cp < line.len && (line.data[cp] == ' ' || line.data[cp] == '\t')) cp++;
            if (out_blk_flag) *out_blk_flag = GD_FMT_CHECKBOX;
            return cp;
        }
        if (out_blk_flag) *out_blk_flag = GD_FMT_BULLET;
        return ap;
    }
    if (ascii_is_digit(line.data[ind])) {
        isize dp = ind;
        while (dp < line.len && ascii_is_digit(line.data[dp]) && dp - ind < GD_MAX_ORD_DIGS) dp++;
        if (dp > ind && dp + 1 < line.len && (line.data[dp] == '.' || line.data[dp] == ')') &&
            (line.data[dp + 1] == ' ' || line.data[dp + 1] == '\t')) {
            if (out_blk_flag) *out_blk_flag = GD_FMT_NUMBERED;
            return dp + 2;
        }
    }
    return 0;
}

static u32 gdocs_detect_fmt_at_cursor(const NoteTab *tab) {
    if (!tab || tab->is_diff || tab->doc.is_binary) return 0u;
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    i64 lstart = 0;
    i64 lread = doc_read_line(&tab->doc, cur_ln, lbuf, NOTE_LINE_READ_CAP, &lstart, 0);
    Str line = str_make(lbuf, (isize)lread);
    isize rel = (isize)i64_clamp(0, tab->doc.cursor - lstart, lread);

    u32 fl = 0u;
    u32 blk = 0u;
    (void)gdocs_block_prefix_end(line, &blk);
    if (blk != 0u) fl |= blk;
    else fl |= GD_FMT_NORMAL;

    if (gdocs_pos_in_pair(line, rel, STR("**"), STR("**"))) fl |= GD_FMT_BOLD;
    if (gdocs_pos_in_pair(line, rel, STR("*"), STR("*"))) fl |= GD_FMT_ITALIC;
    if (gdocs_pos_in_pair(line, rel, STR("<u>"), STR("</u>"))) fl |= GD_FMT_UNDERLINE;
    if (gdocs_pos_in_pair(line, rel, STR("~~"), STR("~~"))) fl |= GD_FMT_STRIKE;
    if (gdocs_pos_in_pair(line, rel, STR("=="), STR("=="))) fl |= GD_FMT_HIGHLIGHT;
    if (gdocs_pos_in_pair(line, rel, STR("`"), STR("`"))) fl |= GD_FMT_CODE;

    scratch_end(scratch);
    return fl;
}

static isize gdocs_strip_inline_line(Str line, u8 *dst) {
    isize w = 0;
    isize p = 0;
    while (p < line.len) {
        u8 ch = line.data[p];
        if (ch == '\\' && p + 1 < line.len) {
            dst[w++] = ch;
            dst[w++] = line.data[p + 1];
            p += 2;
            continue;
        }
        if (ch == '<') {
            if (p + GD_U_OPEN_LEN <= line.len &&
                str_eq_nocase(str_slice(line, p, p + GD_U_OPEN_LEN), STR("<u>"))) {
                p += GD_U_OPEN_LEN;
                continue;
            }
            if (p + GD_U_CLOSE_LEN <= line.len &&
                str_eq_nocase(str_slice(line, p, p + GD_U_CLOSE_LEN), STR("</u>"))) {
                p += GD_U_CLOSE_LEN;
                continue;
            }
        }
        if (p + 1 < line.len && ((ch == '*' && line.data[p + 1] == '*') ||
                                 (ch == '~' && line.data[p + 1] == '~') ||
                                 (ch == '=' && line.data[p + 1] == '='))) {
            p += 2;
            continue;
        }
        if (ch == '*' || ch == '`') {
            p++;
            continue;
        }
        dst[w++] = ch;
        p++;
    }
    return w;
}

static isize gdocs_strip_md_text(Str src, b32 strip_blocks, u8 *dst) {
    isize w = 0;
    isize p = 0;
    while (p < src.len) {
        isize ls = p;
        while (p < src.len && src.data[p] != '\n' && src.data[p] != '\r') p++;
        Str line = str_slice(src, ls, p);
        isize body_s = strip_blocks ? gdocs_block_prefix_end(line, 0) : 0;
        w += gdocs_strip_inline_line(str_slice(line, body_s, line.len), dst + w);
        if (p < src.len) {
            if (src.data[p] == '\r' && p + 1 < src.len && src.data[p + 1] == '\n') {
                dst[w++] = '\r';
                dst[w++] = '\n';
                p += 2;
            } else {
                dst[w++] = src.data[p++];
            }
        }
    }
    return w;
}

static void gdocs_finish_doc_edit(NoteApp *app, NoteTab *tab, f64 now_sec, const char *status) {
    if (!app || !tab) return;
    if (tab->is_scratch && tab->scratch_dirty_since <= 0.0) {
        tab->scratch_dirty_since = now_sec;
    }
    tab->max_scroll_valid = 0;
    app->fast_paint.valid = 0;
    note_app_ensure_cursor_visible(app, tab);
    note_app_refresh_tab_meta(app, tab);
    note_app_sync_window_title(app);
    if (status && status[0]) note_app_set_status(app, status);
}

/* ---- 1. Clear Formatting (Ctrl+\) ---- */

b32 note_gdocs_clear_formatting(NoteApp *app, f64 now_sec) {
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff || tab->doc.is_binary) return 0;

    i64 lo = 0;
    i64 hi = 0;
    b32 had_sel = doc_sel_range(&tab->doc, &lo, &hi);
    if (!had_sel) {
        i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
        doc_line_bounds(&tab->doc, cur_ln, &lo, &hi, 0);
    }
    i64 span = hi - lo;
    if (span <= 0 || span > (i64)GD_MAX_OP_BYTES) return 0;

    u8 *src = (u8 *)os_mem_alloc((usize)span);
    u8 *dst = (u8 *)os_mem_alloc((usize)span);
    if (!src || !dst) {
        os_mem_free(src);
        os_mem_free(dst);
        return 0;
    }

    i64 got = doc_read_bytes(&tab->doc, lo, src, span);
    isize out_len = gdocs_strip_md_text(str_make(src, (isize)got), 1, dst);
    b32 ok = 0;
    if (out_len == (isize)got && mem_eq(src, dst, (usize)out_len)) {
        note_app_set_status(app, "No formatting to clear");
    } else {
        tab->doc.sel_anchor = lo;
        tab->doc.cursor = hi;
        tab->doc.has_sel = 1;
        ok = doc_insert_text(&tab->doc, str_make(dst, out_len), now_sec, 0);
        if (ok) {
            if (had_sel) {
                tab->doc.sel_anchor = lo;
                tab->doc.cursor = lo + (i64)out_len;
                tab->doc.has_sel = (out_len > 0) ? 1 : 0;
            } else {
                tab->doc.cursor = i64_clamp(0, lo + (i64)out_len, tab->doc.total_bytes);
                doc_clear_sel(&tab->doc);
            }
            gdocs_finish_doc_edit(app, tab, now_sec, "Cleared formatting");
        }
    }

    os_mem_free(dst);
    os_mem_free(src);
    return ok;
}

/* ---- 2. Paint Format Copy (Ctrl+Alt+C) & Apply (Ctrl+Alt+V) ---- */

void note_gdocs_paint_format_copy(NoteApp *app, b32 lock_mode) {
    if (!app) return;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff || tab->doc.is_binary) {
        app->paint_fmt_active = 0;
        app->paint_fmt_locked = 0;
        app->paint_fmt_flags = 0u;
        return;
    }
    app->paint_fmt_flags = gdocs_detect_fmt_at_cursor(tab);
    app->paint_fmt_active = 1;
    app->paint_fmt_locked = lock_mode ? 1 : 0;
    app->fast_paint.valid = 0;
    note_app_set_status(app, lock_mode ? "Format locked (Ctrl+Alt+V to apply repeatedly)"
                                       : "Format copied (Ctrl+Alt+V to apply)");
}

static void gdocs_buf_append(u8 *dst, isize *io_len, isize cap, Str s) {
    if (!dst || !io_len || s.len <= 0 || *io_len + s.len > cap) return;
    mem_copy(dst + *io_len, s.data, (usize)s.len);
    *io_len += s.len;
}

static Str gdocs_block_prefix_for_flags(u32 fl) {
    if (fl & GD_FMT_H1) return STR("# ");
    if (fl & GD_FMT_H2) return STR("## ");
    if (fl & GD_FMT_H3) return STR("### ");
    if (fl & GD_FMT_QUOTE) return STR("> ");
    if (fl & GD_FMT_CHECKBOX) return STR("- [ ] ");
    if (fl & GD_FMT_BULLET) return STR("- ");
    if (fl & GD_FMT_NUMBERED) return STR("1. ");
    return STR_EMPTY;
}

static void gdocs_emit_wrapped_line(u8 *dst, isize *io_len, isize cap, Str clean_line,
                                    u32 fl, b32 apply_block) {
    if (apply_block) {
        Str pfx = gdocs_block_prefix_for_flags(fl);
        if (pfx.len > 0 && clean_line.len > 0) gdocs_buf_append(dst, io_len, cap, pfx);
    }
    if (clean_line.len <= 0) return;

    if (fl & GD_FMT_BOLD)      gdocs_buf_append(dst, io_len, cap, STR("**"));
    if (fl & GD_FMT_ITALIC)    gdocs_buf_append(dst, io_len, cap, STR("*"));
    if (fl & GD_FMT_UNDERLINE) gdocs_buf_append(dst, io_len, cap, STR("<u>"));
    if (fl & GD_FMT_STRIKE)    gdocs_buf_append(dst, io_len, cap, STR("~~"));
    if (fl & GD_FMT_HIGHLIGHT) gdocs_buf_append(dst, io_len, cap, STR("=="));
    if (fl & GD_FMT_CODE)      gdocs_buf_append(dst, io_len, cap, STR("`"));
    gdocs_buf_append(dst, io_len, cap, clean_line);
    if (fl & GD_FMT_CODE)      gdocs_buf_append(dst, io_len, cap, STR("`"));
    if (fl & GD_FMT_HIGHLIGHT) gdocs_buf_append(dst, io_len, cap, STR("=="));
    if (fl & GD_FMT_STRIKE)    gdocs_buf_append(dst, io_len, cap, STR("~~"));
    if (fl & GD_FMT_UNDERLINE) gdocs_buf_append(dst, io_len, cap, STR("</u>"));
    if (fl & GD_FMT_ITALIC)    gdocs_buf_append(dst, io_len, cap, STR("*"));
    if (fl & GD_FMT_BOLD)      gdocs_buf_append(dst, io_len, cap, STR("**"));
}

b32 note_gdocs_paint_format_apply(NoteApp *app, f64 now_sec) {
    if (!app || !app->paint_fmt_active) return 0;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff || tab->doc.is_binary) return 0;

    i64 lo = 0;
    i64 hi = 0;
    b32 had_sel = doc_sel_range(&tab->doc, &lo, &hi);
    if (!had_sel) {
        i64 cur_ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
        doc_line_bounds(&tab->doc, cur_ln, &lo, &hi, 0);
    }
    i64 span = hi - lo;
    if (span <= 0 || span > (i64)GD_MAX_OP_BYTES) return 0;

    u8 *src = (u8 *)os_mem_alloc((usize)span);
    u8 *stripped = (u8 *)os_mem_alloc((usize)span);
    if (!src || !stripped) {
        os_mem_free(src);
        os_mem_free(stripped);
        return 0;
    }

    i64 got = doc_read_bytes(&tab->doc, lo, src, span);
    isize line_cnt = 1;
    for (i64 i = 0; i < got; ++i) {
        if (src[i] == '\n' || src[i] == '\r') line_cnt++;
    }
    isize out_cap = (isize)got + line_cnt * GD_WRAP_EXTRA_LINE + GD_WRAP_EXTRA_LINE;
    u8 *out = (u8 *)os_mem_alloc((usize)out_cap);
    if (!out) {
        os_mem_free(stripped);
        os_mem_free(src);
        return 0;
    }

    b32 at_line_start = (lo == 0 || doc_byte_at(&tab->doc, lo - 1) == '\n' ||
                         doc_byte_at(&tab->doc, lo - 1) == '\r') ? 1 : 0;
    u32 fl = app->paint_fmt_flags;
    isize out_len = 0;
    isize p = 0;
    b32 first_line = 1;
    while (p < (isize)got) {
        isize ls = p;
        while (p < (isize)got && src[p] != '\n' && src[p] != '\r') p++;
        b32 do_blk = (!had_sel || !first_line || at_line_start) ? 1 : 0;
        Str raw_line = str_make(src + ls, p - ls);
        isize body_s = do_blk ? gdocs_block_prefix_end(raw_line, 0) : 0;
        isize clen = gdocs_strip_inline_line(str_slice(raw_line, body_s, raw_line.len), stripped);
        gdocs_emit_wrapped_line(out, &out_len, out_cap, str_make(stripped, clen), fl, do_blk);
        first_line = 0;
        if (p < (isize)got) {
            if (src[p] == '\r' && p + 1 < (isize)got && src[p + 1] == '\n') {
                gdocs_buf_append(out, &out_len, out_cap, STR("\r\n"));
                p += 2;
            } else {
                gdocs_buf_append(out, &out_len, out_cap, str_make(src + p, 1));
                p++;
            }
        }
    }

    note_undo_begin_group(&tab->doc);
    tab->doc.sel_anchor = lo;
    tab->doc.cursor = hi;
    tab->doc.has_sel = 1;
    b32 ok = doc_insert_text(&tab->doc, str_make(out, out_len), now_sec, 0);
    note_undo_end_group(&tab->doc);

    if (ok) {
        if (had_sel) {
            tab->doc.sel_anchor = lo;
            tab->doc.cursor = lo + (i64)out_len;
            tab->doc.has_sel = (out_len > 0) ? 1 : 0;
        } else {
            tab->doc.cursor = i64_clamp(0, lo + (i64)out_len, tab->doc.total_bytes);
            doc_clear_sel(&tab->doc);
        }
        if (!app->paint_fmt_locked) app->paint_fmt_active = 0;
        gdocs_finish_doc_edit(app, tab, now_sec, "Applied copied format");
    }

    os_mem_free(out);
    os_mem_free(stripped);
    os_mem_free(src);
    return ok;
}

/* ---- 3. Paste Plain Text (Ctrl+Shift+V) ---- */

static b32 gdocs_tag_is_block_break(Str tag) {
    return str_eq_nocase(tag, STR("br")) || str_eq_nocase(tag, STR("br/")) ||
           str_eq_nocase(tag, STR("/p")) || str_eq_nocase(tag, STR("/div")) ||
           str_eq_nocase(tag, STR("/li")) || str_eq_nocase(tag, STR("/tr")) ||
           str_eq_nocase(tag, STR("/h1")) || str_eq_nocase(tag, STR("/h2")) ||
           str_eq_nocase(tag, STR("/h3"));
}

static isize gdocs_clean_plain_paste(Str clip, u8 *dst) {
    isize w = 0;
    isize p = 0;
    while (p < clip.len) {
        u8 ch = clip.data[p];
        if (ch == (u8)GD_UTF8_BOM_B0 && p + 2 < clip.len &&
            clip.data[p + 1] == (u8)GD_UTF8_BOM_B1 && clip.data[p + 2] == (u8)GD_UTF8_BOM_B2) {
            p += GD_UTF8_3B_LEN;
            continue;
        }
        if (ch == (u8)GD_UTF8_2B_NBSP_B0 && p + 1 < clip.len &&
            clip.data[p + 1] == (u8)GD_UTF8_2B_NBSP_B1) {
            dst[w++] = ' ';
            p += 2;
            continue;
        }
        if (ch == (u8)GD_UTF8_3B_LEAD && p + 2 < clip.len &&
            clip.data[p + 1] == (u8)GD_UTF8_PUNCT_B1) {
            u8 b2 = clip.data[p + 2];
            if (b2 == (u8)GD_UTF8_ZWSP_B2) {
                p += GD_UTF8_3B_LEN;
                continue;
            }
            if (b2 == (u8)GD_UTF8_LDQ_B2 || b2 == (u8)GD_UTF8_RDQ_B2) {
                dst[w++] = '"';
                p += GD_UTF8_3B_LEN;
                continue;
            }
            if (b2 == (u8)GD_UTF8_LSQ_B2 || b2 == (u8)GD_UTF8_RSQ_B2) {
                dst[w++] = '\'';
                p += GD_UTF8_3B_LEN;
                continue;
            }
            if (b2 == (u8)GD_UTF8_NDASH_B2 || b2 == (u8)GD_UTF8_MDASH_B2) {
                dst[w++] = '-';
                p += GD_UTF8_3B_LEN;
                continue;
            }
        }
        if (ch == '<' && p + 1 < clip.len && (ascii_is_alpha(clip.data[p + 1]) || clip.data[p + 1] == '/')) {
            isize gt = p + 1;
            while (gt < clip.len && clip.data[gt] != '>' && clip.data[gt] != '\n') gt++;
            if (gt < clip.len && clip.data[gt] == '>') {
                isize name_e = p + 1;
                while (name_e < gt && !ascii_is_space(clip.data[name_e])) name_e++;
                if (gdocs_tag_is_block_break(str_slice(clip, p + 1, name_e))) {
                    if (w > 0 && dst[w - 1] != '\n') dst[w++] = '\n';
                }
                p = gt + 1;
                continue;
            }
        }
        if (ch == '&') {
            isize sc = p + 1;
            while (sc < clip.len && sc - p < GD_ENTITY_MAX_LEN && clip.data[sc] != ';' &&
                   !ascii_is_space(clip.data[sc])) sc++;
            if (sc < clip.len && clip.data[sc] == ';') {
                Str ent = str_slice(clip, p + 1, sc);
                u8 rep = 0;
                if (str_eq_nocase(ent, STR("amp"))) rep = '&';
                else if (str_eq_nocase(ent, STR("lt"))) rep = '<';
                else if (str_eq_nocase(ent, STR("gt"))) rep = '>';
                else if (str_eq_nocase(ent, STR("quot"))) rep = '"';
                else if (str_eq_nocase(ent, STR("#39")) || str_eq_nocase(ent, STR("apos"))) rep = '\'';
                else if (str_eq_nocase(ent, STR("nbsp"))) rep = ' ';
                if (rep != 0) {
                    dst[w++] = rep;
                    p = sc + 1;
                    continue;
                }
            }
        }
        if (p + 1 < clip.len && ((ch == '*' && clip.data[p + 1] == '*') ||
                                 (ch == '~' && clip.data[p + 1] == '~') ||
                                 (ch == '=' && clip.data[p + 1] == '='))) {
            p += 2;
            continue;
        }
        if (ch == '`') {
            p++;
            continue;
        }
        if (ch == '\r') {
            if (p + 1 < clip.len && clip.data[p + 1] == '\n') p++;
            dst[w++] = '\n';
            p++;
            continue;
        }
        dst[w++] = ch;
        p++;
    }
    return w;
}

b32 note_gdocs_paste_plain(NoteApp *app, f64 now_sec) {
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff || tab->doc.is_binary) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    Str clip = os_clipboard_get(scratch.arena);
    if (clip.len <= 0) {
        scratch_end(scratch);
        return 0;
    }

    u8 *dst = (u8 *)os_mem_alloc((usize)clip.len + 1);
    if (!dst) {
        scratch_end(scratch);
        return 0;
    }
    isize out_len = gdocs_clean_plain_paste(clip, dst);
    b32 ok = doc_paste_text(&tab->doc, str_make(dst, out_len), now_sec);
    if (ok) gdocs_finish_doc_edit(app, tab, now_sec, "Pasted plain text");

    os_mem_free(dst);
    scratch_end(scratch);
    return ok;
}

/* ---- 4. Persistent Live Word Count Toggle (Ctrl+Shift+C) ---- */

void note_gdocs_toggle_word_count(NoteApp *app) {
    if (!app) return;
    app->show_word_count = !app->show_word_count;
    app->fast_paint.valid = 0;
    note_app_mark_config_dirty(app, 1, app->last_time_sec);
    note_app_set_status(app, app->show_word_count ? "Live Word Count ON" : "Live Word Count OFF");
}

/* ---- 5. Insert Link Modal (Ctrl+K, POP_LINK) ---- */

void note_gdocs_open_link_popover(NoteApp *app) {
    if (!app) return;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff || tab->doc.is_binary) return;

    note_app_close_popover(app, 1);
    textbox_clear(&app->link_label_box);
    textbox_clear(&app->link_url_box);

    i64 lo = 0;
    i64 hi = 0;
    if (doc_sel_range(&tab->doc, &lo, &hi) && hi > lo) {
        i64 want = i64_min(hi - lo, (i64)BASE_TEXTBOX_CAP - 1);
        u8 buf[BASE_TEXTBOX_CAP];
        i64 got = doc_read_bytes(&tab->doc, lo, buf, want);
        isize len = 0;
        while (len < (isize)got && buf[len] != '\n' && buf[len] != '\r') len++;
        Str sel = str_trim(str_make(buf, len));
        if (sel.len > 0) {
            textbox_set(&app->link_label_box, sel);
            if (str_starts_with_nocase(sel, STR("http://")) ||
                str_starts_with_nocase(sel, STR("https://"))) {
                textbox_set(&app->link_url_box, sel);
            }
        }
    }

    app->popover = POP_LINK;
    app->focus = (app->link_label_box.len > 0) ? FOCUS_LINK_URL : FOCUS_LINK_LABEL;
    if (app->focus == FOCUS_LINK_URL) textbox_select_all(&app->link_url_box);
    app->fast_paint.valid = 0;
}

static b32 gdocs_commit_link(NoteApp *app, f64 now_sec) {
    if (!app) return 0;
    NoteTab *tab = note_app_active_tab(app);
    Str lbl = str_trim(textbox_str(&app->link_label_box));
    Str url = str_trim(textbox_str(&app->link_url_box));
    note_app_close_popover(app, 0);
    app->focus = FOCUS_EDITOR;
    if (!tab || tab->is_diff || tab->doc.is_binary) return 0;
    if (lbl.len <= 0 && url.len <= 0) return 0;
    if (lbl.len <= 0) lbl = url;
    if (url.len <= 0) url = lbl;

    Str md_link = str_fmt(&app->frame, "[%.*s](%.*s)",
                          (i32)lbl.len, lbl.cdata, (i32)url.len, url.cdata);
    b32 ok = doc_insert_text(&tab->doc, md_link, now_sec, 0);
    if (ok) gdocs_finish_doc_edit(app, tab, now_sec, "Inserted link");
    return ok;
}

static b32 gdocs_modal_begin(NoteUi *ui, Str surf_name, Str title, i32 pw, i32 ph,
                             i32 f12, UiFrame *out_puf, Rect *out_body) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    Rect bounds = rect_make(0, 0, c->w, c->h);
    Rect pop_rect = rect_clamp_in(rect_make((c->w - pw) / 2, (c->h - ph) / 2, pw, ph),
                                  bounds, GD_MODAL_CLAMP_M);
    b32 allow = !app->anchors.clicked_chrome_toggle;
    if (allow && !ui_region_contains(pop_rect, inp->mouse_x, inp->mouse_y) &&
        (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT])) {
        note_app_close_popover(app, 0);
        app->focus = FOCUS_EDITOR;
        *ui->f.needs_redraw = 1;
        return 0;
    }

    *out_puf = ui->f;
    out_puf->allow_input = allow;

    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER);
    note_surface_begin(c, NOTE_WT_POPOVER, surf_name, bounds, UI_WF_NONE);
    draw_rect_fill(c, bounds, rgba(0, 0, 0, GD_MODAL_SCRIM_A));
    draw_soft_shadow(c, pop_rect, GD_MODAL_SHAD_LAY, GD_MODAL_SHAD_A);
    draw_rect_fill(c, pop_rect, th->bar_bg);
    draw_rect_outline(c, pop_rect, th->bar_border, 1);

    Rect client = {0};
    Rect hdr_r = note_pop_hdr_begin(c, th, pop_rect, z, &client);
    if (note_pop_hdr_close(out_puf, th, &hdr_r)) {
        note_app_close_popover(app, 0);
        app->focus = FOCUS_EDITOR;
        *ui->f.needs_redraw = 1;
        note_surface_end(c);
        return 0;
    }
    note_pop_hdr_title(app, c, th, hdr_r, z, f12, title);
    *out_body = rect_pad(client, ui_sc(z, GD_PAD_DP, GD_PAD_MIN));
    return 1;
}

static i32 gdocs_modal_footer(const UiFrame *puf, Rect *body, f32 z, i32 f12,
                              i32 btn_h, i32 gap, Str primary_lbl) {
    Rect btn_row = rect_cut_bottom(body, btn_h);
    i32 bpad = ui_sc(z, GD_BTN_PAD_DP, GD_BTN_PAD_MIN);
    Str s_can = STR("Cancel");
    i32 w_pri = os_text_width(OS_FONT_BOLD, f12, primary_lbl) + bpad * 2;
    i32 w_can = os_text_width(OS_FONT_REGULAR, f12, s_can) + bpad * 2;
    Rect r_pri = rect_cut_right(&btn_row, w_pri);
    (void)rect_cut_right(&btn_row, gap);
    Rect r_can = rect_cut_right(&btn_row, w_can);
    if (ui_button(puf, r_pri, primary_lbl, f12, 1, 1, 1, 0).clicked) return 1;
    if (ui_button(puf, r_can, s_can, f12, 1, 0, 0, 0).clicked) return -1;
    return 0;
}

void note_draw_link_popover(NoteUi *ui) {
    if (!ui || !ui->app || !ui->f.c || !ui->f.inp) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 lh12 = os_font_metrics(OS_FONT_REGULAR, f12).line_height;
    i32 pad = ui_sc(z, GD_PAD_DP, GD_PAD_MIN);
    i32 gap = ui_sc(z, GD_GAP_DP, GD_GAP_MIN);
    i32 sgap = ui_sc(z, GD_SMALL_GAP_DP, 2);
    i32 tb_h = ui_sc(z, GD_TB_H_DP, GD_TB_MIN_H);
    i32 btn_h = ui_sc(z, GD_BTN_H_DP, GD_BTN_MIN_H);
    i32 hdr_h = note_pop_hdr_height(z);

    i32 pw = i32_min(ui_sc(z, GD_LINK_W_DP, GD_LINK_MIN_W), i32_max(GD_LINK_MIN_W, c->w - GD_MODAL_EDGE_PAD));
    i32 ph = i32_max(GD_LINK_MIN_H,
                     2 + hdr_h + 1 + pad * 2 + lh12 + sgap + tb_h + gap + lh12 + sgap + tb_h + gap + btn_h);
    UiFrame puf = {0};
    Rect body = {0};
    if (!gdocs_modal_begin(ui, STR("link_popover"), STR("Insert Link"), pw, ph, f12, &puf, &body)) {
        return;
    }

    Rect lbl1_r = rect_cut_top(&body, lh12);
    draw_text(c, OS_FONT_REGULAR, f12, lbl1_r.x, lbl1_r.y, STR("Text"), th->muted_text);
    (void)rect_cut_top(&body, sgap);
    Rect tb1_r = rect_cut_top(&body, tb_h);
    if (ui_textbox(&puf, tb1_r, &app->link_label_box, STR("Link label"), app->focus == FOCUS_LINK_LABEL)) {
        app->focus = FOCUS_LINK_LABEL;
        app->anchors.textbox_clicked = 1;
        *ui->f.needs_redraw = 1;
    }

    (void)rect_cut_top(&body, gap);
    Rect lbl2_r = rect_cut_top(&body, lh12);
    draw_text(c, OS_FONT_REGULAR, f12, lbl2_r.x, lbl2_r.y, STR("URL / Path"), th->muted_text);
    (void)rect_cut_top(&body, sgap);
    Rect tb2_r = rect_cut_top(&body, tb_h);
    if (ui_textbox(&puf, tb2_r, &app->link_url_box, STR("https://example.com"), app->focus == FOCUS_LINK_URL)) {
        app->focus = FOCUS_LINK_URL;
        app->anchors.textbox_clicked = 1;
        *ui->f.needs_redraw = 1;
    }

    i32 act = gdocs_modal_footer(&puf, &body, z, f12, btn_h, gap, STR("Insert Link"));
    if (act > 0) {
        (void)gdocs_commit_link(app, ui->now_sec);
        *ui->f.needs_redraw = 1;
    } else if (act < 0) {
        note_app_close_popover(app, 0);
        app->focus = FOCUS_EDITOR;
        *ui->f.needs_redraw = 1;
    }

    note_surface_end(c);
}

/* ---- 6. Margin Comment Modal (Ctrl+Alt+M, POP_COMMENT) ---- */

void note_gdocs_open_comment_popover(NoteApp *app) {
    if (!app) return;
    NoteTab *tab = note_app_active_tab(app);
    if (!tab || tab->is_diff) return;

    note_app_close_popover(app, 1);
    textbox_clear(&app->comment_box);
    app->popover = POP_COMMENT;
    app->focus = FOCUS_COMMENT;
    app->fast_paint.valid = 0;
}

static b32 gdocs_commit_comment(NoteApp *app) {
    if (!app) return 0;
    NoteTab *tab = note_app_active_tab(app);
    Str txt = str_trim(textbox_str(&app->comment_box));
    note_app_close_popover(app, 0);
    app->focus = FOCUS_EDITOR;
    if (!tab || tab->is_diff || txt.len <= 0) return 0;

    if (!app->overlays && app->perm.cur) {
        app->overlays = arena_push(&app->perm, NoteOverlay, NOTE_MAX_OVERLAYS);
    }
    if (!app->overlays || app->overlay_count >= NOTE_MAX_OVERLAYS) {
        note_app_set_status(app, "Comment limit reached");
        return 0;
    }

    NoteOverlay *ov = &app->overlays[app->overlay_count++];
    mem_zero(ov, sizeof(*ov));
    ov->tab_idx = app->active_tab;
    ov->kind = OVL_HINT;
    cstr_copy(ov->label, NOTE_OVL_LABEL_CAP, txt);
    cstr_copy_cstr(ov->author, NOTE_OVL_AUTHOR_CAP, "You");

    i64 lo = 0;
    i64 hi = 0;
    if (doc_sel_range(&tab->doc, &lo, &hi) && hi > lo) {
        ov->line = doc_line_from_offset(&tab->doc, lo);
        i64 ls = 0;
        i64 le = 0;
        doc_line_bounds(&tab->doc, ov->line, &ls, &le, 0);
        i32 c0 = (i32)i64_clamp(0, lo - ls, (i64)I32_MAX);
        i32 c1 = (i32)i64_clamp((i64)c0, i64_min(hi, le) - ls, (i64)I32_MAX);
        if (c1 > c0) {
            ov->col_start = c0;
            ov->col_end = c1;
        }
    } else {
        ov->line = doc_line_from_offset(&tab->doc, tab->doc.cursor);
    }
    note_overlays_sync_offsets(app, ov);
    app->overlay_cur = app->overlay_count - 1;
    app->fast_paint.valid = 0;
    note_app_set_status(app, "Added margin comment");
    return 1;
}

void note_draw_comment_popover(NoteUi *ui) {
    if (!ui || !ui->app || !ui->f.c || !ui->f.inp) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 lh12 = os_font_metrics(OS_FONT_REGULAR, f12).line_height;
    i32 pad = ui_sc(z, GD_PAD_DP, GD_PAD_MIN);
    i32 gap = ui_sc(z, GD_GAP_DP, GD_GAP_MIN);
    i32 sgap = ui_sc(z, GD_SMALL_GAP_DP, 2);
    i32 tb_h = ui_sc(z, GD_TB_H_DP, GD_TB_MIN_H);
    i32 btn_h = ui_sc(z, GD_BTN_H_DP, GD_BTN_MIN_H);
    i32 hdr_h = note_pop_hdr_height(z);

    i32 pw = i32_min(ui_sc(z, GD_CMT_W_DP, GD_CMT_MIN_W), i32_max(GD_CMT_MIN_W, c->w - GD_MODAL_EDGE_PAD));
    i32 ph = i32_max(GD_CMT_MIN_H, 2 + hdr_h + 1 + pad * 2 + lh12 + sgap + tb_h + gap + btn_h);
    UiFrame puf = {0};
    Rect body = {0};
    if (!gdocs_modal_begin(ui, STR("comment_popover"), STR("Add Margin Comment"), pw, ph, f12, &puf, &body)) {
        return;
    }

    NoteTab *tab = note_app_active_tab(app);
    i64 ln = tab ? (doc_line_from_offset(&tab->doc, tab->doc.cursor) + 1) : 1;
    Str hint = str_fmt(&app->frame, "Comment on line %lld (author: You)", ln);
    Rect lbl_r = rect_cut_top(&body, lh12);
    draw_text(c, OS_FONT_REGULAR, f12, lbl_r.x, lbl_r.y, hint, th->muted_text);

    (void)rect_cut_top(&body, sgap);
    Rect tb_r = rect_cut_top(&body, tb_h);
    if (ui_textbox(&puf, tb_r, &app->comment_box, STR("Write a margin note..."), app->focus == FOCUS_COMMENT)) {
        app->focus = FOCUS_COMMENT;
        app->anchors.textbox_clicked = 1;
        *ui->f.needs_redraw = 1;
    }

    i32 act = gdocs_modal_footer(&puf, &body, z, f12, btn_h, gap, STR("Add Comment"));
    if (act > 0) {
        (void)gdocs_commit_comment(app);
        *ui->f.needs_redraw = 1;
    } else if (act < 0) {
        note_app_close_popover(app, 0);
        app->focus = FOCUS_EDITOR;
        *ui->f.needs_redraw = 1;
    }

    note_surface_end(c);
}

/* ---- 7. Shared Popover Key Dispatch (POP_LINK, POP_COMMENT, POP_HISTORY) ---- */

b32 note_handle_gdocs_popover_keys(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw) {
    if (!app || !inp) return 0;
    if (app->popover == POP_HISTORY) {
        return note_history_handle_keys(app, inp, now_sec, out_redraw);
    }
    if (app->popover != POP_LINK && app->popover != POP_COMMENT) return 0;

    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        if (k == OS_KEY_ESCAPE) {
            note_app_close_popover(app, 0);
            app->focus = FOCUS_EDITOR;
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        if (app->popover == POP_LINK && k == OS_KEY_TAB &&
            !(m & OS_MOD_CTRL) && !(m & OS_MOD_ALT)) {
            if (app->focus == FOCUS_LINK_LABEL) {
                app->focus = FOCUS_LINK_URL;
                textbox_select_all(&app->link_url_box);
            } else {
                app->focus = FOCUS_LINK_LABEL;
                textbox_select_all(&app->link_label_box);
            }
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
        if (k == OS_KEY_RETURN) {
            if (app->popover == POP_LINK) (void)gdocs_commit_link(app, now_sec);
            else (void)gdocs_commit_comment(app);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
    }

    if (!inp->ime_active) {
        TextBox *tb = (app->popover == POP_COMMENT)
                          ? &app->comment_box
                          : ((app->focus == FOCUS_LINK_URL) ? &app->link_url_box : &app->link_label_box);
        b32 submit = 0;
        if (textbox_handle_input(tb, inp, &app->frame, &submit)) {
            if (out_redraw) *out_redraw = 1;
        }
        if (submit) {
            if (app->popover == POP_LINK) (void)gdocs_commit_link(app, now_sec);
            else (void)gdocs_commit_comment(app);
            if (out_redraw) *out_redraw = 1;
        }
    }
    return 1;
}
