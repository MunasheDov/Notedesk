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

#include "app/note_word_shared.h"

b32 note_history_handle_keys(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw);

enum {
    GD_MAX_OP_BYTES     = 256 * 1024,
    GD_WRAP_EXTRA_LINE  = 48,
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

static isize gdocs_block_prefix_end(Str line) {
    NoteWordBlockPrefix bp = note_word_parse_block_prefix(line, 0);
    return (bp.kind != 0) ? bp.pfx_end : 0;
}

static u32 gdocs_detect_fmt_at_cursor(const NoteTab *tab) {
    if (!tab || tab->is_diff || tab->doc.is_binary) return 0u;
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    u32 fl = note_word_detect_cursor_fmt(tab, lbuf, 0, 0);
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
        isize body_s = strip_blocks ? gdocs_block_prefix_end(line) : 0;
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

typedef struct {
    NoteTab *tab;
    i64      lo;
    i64      hi;
    b32      had_sel;
    u8      *src;
    u8      *work;
    i64      got;
} GdocsRangeOp;

static b32 gdocs_range_op_begin(NoteApp *app, GdocsRangeOp *op) {
    mem_zero(op, sizeof(*op));
    op->tab = note_app_active_tab(app);
    if (!op->tab || op->tab->is_diff || op->tab->doc.is_binary) return 0;

    op->had_sel = doc_sel_range(&op->tab->doc, &op->lo, &op->hi);
    if (!op->had_sel) {
        i64 cur_ln = doc_line_from_offset(&op->tab->doc, op->tab->doc.cursor);
        doc_line_bounds(&op->tab->doc, cur_ln, &op->lo, &op->hi, 0);
    }
    i64 span = op->hi - op->lo;
    if (span <= 0 || span > (i64)GD_MAX_OP_BYTES) return 0;

    op->src = (u8 *)os_mem_alloc((usize)span);
    op->work = (u8 *)os_mem_alloc((usize)span);
    if (!op->src || !op->work) {
        os_mem_free(op->src);
        os_mem_free(op->work);
        mem_zero(op, sizeof(*op));
        return 0;
    }
    op->got = doc_read_bytes(&op->tab->doc, op->lo, op->src, span);
    return 1;
}

static b32 gdocs_range_op_commit(NoteApp *app, const GdocsRangeOp *op, Str repl,
                                 b32 group_undo, f64 now_sec, const char *status) {
    NoteTab *tab = op->tab;
    if (group_undo) note_undo_begin_group(&tab->doc);
    tab->doc.sel_anchor = op->lo;
    tab->doc.cursor = op->hi;
    tab->doc.has_sel = 1;
    b32 ok = doc_insert_text(&tab->doc, repl, now_sec, 0);
    if (group_undo) note_undo_end_group(&tab->doc);
    if (ok) {
        if (op->had_sel) {
            tab->doc.sel_anchor = op->lo;
            tab->doc.cursor = op->lo + (i64)repl.len;
            tab->doc.has_sel = (repl.len > 0) ? 1 : 0;
        } else {
            tab->doc.cursor = i64_clamp(0, op->lo + (i64)repl.len, tab->doc.total_bytes);
            doc_clear_sel(&tab->doc);
        }
        gdocs_finish_doc_edit(app, tab, now_sec, status);
    }
    return ok;
}

static void gdocs_range_op_end(GdocsRangeOp *op) {
    os_mem_free(op->work);
    os_mem_free(op->src);
    mem_zero(op, sizeof(*op));
}

/* ---- 1. Clear Formatting (Ctrl+\) ---- */

b32 note_gdocs_clear_formatting(NoteApp *app, f64 now_sec) {
    GdocsRangeOp op = {0};
    if (!gdocs_range_op_begin(app, &op)) return 0;

    isize out_len = gdocs_strip_md_text(str_make(op.src, (isize)op.got), 1, op.work);
    b32 ok = 0;
    if (out_len == (isize)op.got && mem_eq(op.src, op.work, (usize)out_len)) {
        note_app_set_status(app, "No formatting to clear");
    } else {
        ok = gdocs_range_op_commit(app, &op, str_make(op.work, out_len), 0, now_sec, "Cleared formatting");
    }

    gdocs_range_op_end(&op);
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
    if (fl & WORD_FMT_H1) return STR("# ");
    if (fl & WORD_FMT_H2) return STR("## ");
    if (fl & WORD_FMT_H3) return STR("### ");
    if (fl & WORD_FMT_QUOTE) return STR("> ");
    if (fl & WORD_FMT_CHECKBOX) return STR("- [ ] ");
    if (fl & WORD_FMT_BULLET) return STR("- ");
    if (fl & WORD_FMT_NUMBERED) return STR("1. ");
    return STR_EMPTY;
}

static void gdocs_emit_wrapped_line(u8 *dst, isize *io_len, isize cap, Str clean_line,
                                    u32 fl, b32 apply_block) {
    if (apply_block) {
        Str pfx = gdocs_block_prefix_for_flags(fl);
        if (pfx.len > 0 && clean_line.len > 0) gdocs_buf_append(dst, io_len, cap, pfx);
    }
    if (clean_line.len <= 0) return;

    if (fl & WORD_FMT_BOLD)      gdocs_buf_append(dst, io_len, cap, STR("**"));
    if (fl & WORD_FMT_ITALIC)    gdocs_buf_append(dst, io_len, cap, STR("*"));
    if (fl & WORD_FMT_UNDERLINE) gdocs_buf_append(dst, io_len, cap, STR("<u>"));
    if (fl & WORD_FMT_STRIKE)    gdocs_buf_append(dst, io_len, cap, STR("~~"));
    if (fl & WORD_FMT_HIGHLIGHT) gdocs_buf_append(dst, io_len, cap, STR("=="));
    if (fl & WORD_FMT_CODE)      gdocs_buf_append(dst, io_len, cap, STR("`"));
    gdocs_buf_append(dst, io_len, cap, clean_line);
    if (fl & WORD_FMT_CODE)      gdocs_buf_append(dst, io_len, cap, STR("`"));
    if (fl & WORD_FMT_HIGHLIGHT) gdocs_buf_append(dst, io_len, cap, STR("=="));
    if (fl & WORD_FMT_STRIKE)    gdocs_buf_append(dst, io_len, cap, STR("~~"));
    if (fl & WORD_FMT_UNDERLINE) gdocs_buf_append(dst, io_len, cap, STR("</u>"));
    if (fl & WORD_FMT_ITALIC)    gdocs_buf_append(dst, io_len, cap, STR("*"));
    if (fl & WORD_FMT_BOLD)      gdocs_buf_append(dst, io_len, cap, STR("**"));
}

b32 note_gdocs_paint_format_apply(NoteApp *app, f64 now_sec) {
    if (!app || !app->paint_fmt_active) return 0;
    GdocsRangeOp op = {0};
    if (!gdocs_range_op_begin(app, &op)) return 0;

    isize line_cnt = 1;
    for (i64 i = 0; i < op.got; ++i) {
        if (op.src[i] == '\n' || op.src[i] == '\r') line_cnt++;
    }
    isize out_cap = (isize)op.got + line_cnt * GD_WRAP_EXTRA_LINE + GD_WRAP_EXTRA_LINE;
    u8 *out = (u8 *)os_mem_alloc((usize)out_cap);
    if (!out) {
        gdocs_range_op_end(&op);
        return 0;
    }

    b32 at_line_start = (op.lo == 0 || doc_byte_at(&op.tab->doc, op.lo - 1) == '\n' ||
                         doc_byte_at(&op.tab->doc, op.lo - 1) == '\r') ? 1 : 0;
    u32 fl = app->paint_fmt_flags;
    isize out_len = 0;
    isize p = 0;
    b32 first_line = 1;
    while (p < (isize)op.got) {
        isize ls = p;
        while (p < (isize)op.got && op.src[p] != '\n' && op.src[p] != '\r') p++;
        b32 do_blk = (!op.had_sel || !first_line || at_line_start) ? 1 : 0;
        Str raw_line = str_make(op.src + ls, p - ls);
        isize body_s = do_blk ? gdocs_block_prefix_end(raw_line) : 0;
        isize clen = gdocs_strip_inline_line(str_slice(raw_line, body_s, raw_line.len), op.work);
        gdocs_emit_wrapped_line(out, &out_len, out_cap, str_make(op.work, clen), fl, do_blk);
        first_line = 0;
        if (p < (isize)op.got) {
            if (op.src[p] == '\r' && p + 1 < (isize)op.got && op.src[p + 1] == '\n') {
                gdocs_buf_append(out, &out_len, out_cap, STR("\r\n"));
                p += 2;
            } else {
                gdocs_buf_append(out, &out_len, out_cap, str_make(op.src + p, 1));
                p++;
            }
        }
    }

    b32 ok = gdocs_range_op_commit(app, &op, str_make(out, out_len), 1, now_sec, "Applied copied format");
    if (ok && !app->paint_fmt_locked) app->paint_fmt_active = 0;

    os_mem_free(out);
    gdocs_range_op_end(&op);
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
    if (syn_lang_is_code(tab->lang) && tab->lang != SYN_LANG_MARKDOWN &&
        tab->lang != SYN_LANG_HTML && !tab->word_mode) {
        note_app_set_status(app, "Insert Link is only available in Markdown, HTML, or Document modes");
        return;
    }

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

typedef struct {
    i32 f12;
    i32 lh12;
    i32 pad;
    i32 gap;
    i32 sgap;
    i32 tb_h;
    i32 btn_h;
    i32 hdr_h;
} GdocsModalLayout;

static GdocsModalLayout gdocs_modal_layout_calc(const NoteApp *app, f32 z) {
    GdocsModalLayout ml;
    ml.f12 = ui_font_px(z, app->tw.font_ui_sm);
    ml.lh12 = os_font_metrics(OS_FONT_REGULAR, ml.f12).line_height;
    ml.pad = ui_sc(z, GD_PAD_DP, GD_PAD_MIN);
    ml.gap = ui_sc(z, GD_GAP_DP, GD_GAP_MIN);
    ml.sgap = ui_sc(z, GD_SMALL_GAP_DP, 2);
    ml.tb_h = ui_sc(z, GD_TB_H_DP, GD_TB_MIN_H);
    ml.btn_h = ui_sc(z, GD_BTN_H_DP, GD_BTN_MIN_H);
    ml.hdr_h = note_pop_hdr_height(z);
    return ml;
}

static b32 gdocs_modal_open_shell(NoteUi *ui, Str surf_name, Str title, f32 w_dp, i32 min_w,
                                  i32 min_h, i32 n_fields, GdocsModalLayout *out_ml,
                                  UiFrame *out_puf, Rect *out_body) {
    if (!ui || !ui->app || !ui->f.c || !ui->f.inp) return 0;
    GdocsModalLayout ml = gdocs_modal_layout_calc(ui->app, ui->f.scale);
    i32 field_h = ml.lh12 + ml.sgap + ml.tb_h;
    i32 pw = i32_min(ui_sc(ui->f.scale, w_dp, min_w), i32_max(min_w, ui->f.c->w - GD_MODAL_EDGE_PAD));
    i32 ph = i32_max(min_h, 2 + ml.hdr_h + 1 + ml.pad * 2 + field_h * n_fields + ml.gap * n_fields + ml.btn_h);
    *out_ml = ml;
    return note_pop_centered_modal_begin(ui, surf_name, title, pw, ph, ml.f12, ml.pad, out_puf, out_body);
}

static void gdocs_modal_field(NoteUi *ui, const UiFrame *puf, Rect *body, const GdocsModalLayout *ml,
                              Str lbl, TextBox *tb, Str placeholder, NoteFocusKind focus_kind) {
    Rect lr = rect_cut_top(body, ml->lh12);
    draw_text(ui->f.c, OS_FONT_REGULAR, ml->f12, lr.x, lr.y, lbl, ui->th->muted_text);
    (void)rect_cut_top(body, ml->sgap);
    Rect tbr = rect_cut_top(body, ml->tb_h);
    if (ui_textbox(puf, tbr, tb, placeholder, ui->app->focus == focus_kind)) {
        ui->app->focus = focus_kind;
        ui->app->anchors.textbox_clicked = 1;
        *ui->f.needs_redraw = 1;
    }
}

static b32 gdocs_modal_finish(NoteUi *ui, const UiFrame *puf, Rect *body,
                              const GdocsModalLayout *ml, Str primary_lbl) {
    Rect btn_row = rect_cut_bottom(body, ml->btn_h);
    i32 bpad = ui_sc(ui->f.scale, GD_BTN_PAD_DP, GD_BTN_PAD_MIN);
    i32 act = note_pop_two_btn_row(puf, &btn_row, ml->f12, ml->gap, bpad, primary_lbl, STR("Cancel"), 1, 1);
    if (act < 0) {
        note_app_close_popover(ui->app, 0);
        ui->app->focus = FOCUS_EDITOR;
        *ui->f.needs_redraw = 1;
    }
    note_surface_end(ui->f.c);
    return (act > 0) ? 1 : 0;
}

void note_draw_link_popover(NoteUi *ui) {
    GdocsModalLayout ml = {0};
    UiFrame puf = {0};
    Rect body = {0};
    if (!gdocs_modal_open_shell(ui, STR("link_popover"), STR("Insert Link"),
                                GD_LINK_W_DP, GD_LINK_MIN_W, GD_LINK_MIN_H, 2, &ml, &puf, &body)) {
        return;
    }
    gdocs_modal_field(ui, &puf, &body, &ml, STR("Text"), &ui->app->link_label_box,
                      STR("Link label"), FOCUS_LINK_LABEL);
    (void)rect_cut_top(&body, ml.gap);
    gdocs_modal_field(ui, &puf, &body, &ml, STR("URL / Path"), &ui->app->link_url_box,
                      STR("https://example.com"), FOCUS_LINK_URL);
    if (gdocs_modal_finish(ui, &puf, &body, &ml, STR("Insert Link"))) {
        (void)gdocs_commit_link(ui->app, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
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
    ov->tab = tab_h_from_idx0(app->active_tab);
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
    app->overlay_cur = overlay_h_from_idx0(app->overlay_count - 1);
    app->fast_paint.valid = 0;
    note_app_set_status(app, "Added margin comment");
    return 1;
}

void note_draw_comment_popover(NoteUi *ui) {
    GdocsModalLayout ml = {0};
    UiFrame puf = {0};
    Rect body = {0};
    if (!gdocs_modal_open_shell(ui, STR("comment_popover"), STR("Add Margin Comment"),
                                GD_CMT_W_DP, GD_CMT_MIN_W, GD_CMT_MIN_H, 1, &ml, &puf, &body)) {
        return;
    }
    NoteTab *tab = note_app_active_tab(ui->app);
    i64 ln = tab ? (doc_line_from_offset(&tab->doc, tab->doc.cursor) + 1) : 1;
    Str hint = str_fmt(&ui->app->frame, "Comment on line %lld (author: You)", ln);
    gdocs_modal_field(ui, &puf, &body, &ml, hint, &ui->app->comment_box,
                      STR("Write a margin note..."), FOCUS_COMMENT);
    if (gdocs_modal_finish(ui, &puf, &body, &ml, STR("Add Comment"))) {
        (void)gdocs_commit_comment(ui->app);
        *ui->f.needs_redraw = 1;
    }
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
