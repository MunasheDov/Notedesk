#pragma once

/*
 * app/note_md_wysiwyg.h — Obsidian-Style Hybrid Markdown Live-Preview WYSIWYG (Pure C11).
 *
 * Included by app/note_editor_view.h.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, zero verify-ui violations.
 */

#include "app/note_md_img.h"
#include "app/note_links.h"

typedef u8 MdRowKind;
enum {
    MD_ROW_RAW = 0, MD_ROW_PARAGRAPH = 1, MD_ROW_HEADING = 2, MD_ROW_HR = 3, MD_ROW_QUOTE = 4,
    MD_ROW_LIST = 5, MD_ROW_TASK_UNCHECKED = 6, MD_ROW_TASK_CHECKED = 7,
    MD_ROW_FENCE_OPEN = 8, MD_ROW_FENCE_BODY = 9, MD_ROW_FENCE_CLOSE = 10, MD_ROW_IMAGE = 11,
    MD_ROW_TABLE_HDR = 12, MD_ROW_TABLE_SEP = 13, MD_ROW_TABLE_ROW = 14,
};

enum {
    MD_FENCE_LOOKBACK_LINES = 256, MD_FENCE_MIN_LEN = 3, MD_FENCE_MAX_INDENT = 3,
    MD_FENCE_SCAN_CLOSE = 64, MD_FENCE_ESCAPE_SCAN = 256, MD_FENCE_MAX_CLOSE = 32, MD_FENCE_CLOSE_BUF_CAP = 64,
    MD_DETECT_MAX_LINES = 32, MD_DETECT_BUF_CAP = 2048, MD_COPY_MAX_LINES = 4096, MD_COPY_BUF_CAP = 262144,
    MD_H_MAX_LEVEL = 6, MD_H_RULE_LEVEL = 2, MD_HR_MIN_CHARS = 3, MD_QUOTE_MAX_DEPTH = 4, MD_QUOTE_BAR_W = 3,
    MD_LIST_INDENT_UNIT = 16, MD_LIST_INDENT_MIN = 10, MD_LIST_TAB_SPACES = 4, MD_LIST_MAX_INDENT_LV = 8,
    MD_LIST_ORD_MAX_DIGS = 6, MD_LIST_GAP_X = 6, MD_BULLET_SLOT_W = 12, MD_BULLET_SLOT_MIN = 8,
    MD_TASK_BOX_MIN = 12, MD_TASK_PREFIX_LEN = 3, MD_CODE_PAD_X = 10, MD_CODE_PAD_MIN = 6, MD_CODE_HDR_MIN_H = 24,
    MD_COPY_BTN_PAD_X = 8, MD_COPY_BTN_PAD_MIN = 5, MD_INLINE_MAX_STEPS = 4096, MD_INLINE_DELIM_TRIPLE = 3,
    MD_URL_BUF_CAP = 1024, MD_LINE_SPAN_CAP = 256, MD_PAD_XS = 2, MD_PAD_SM = 4, MD_PAD_MD = 8,
    MD_BLEND_DEN = 100, MD_BLEND_ROUND = 50, MD_BLEND_CARD_PCT = 65, MD_BLEND_HDR_PCT = 92,
    MD_BLEND_PILL_PCT = 45, MD_BLEND_QUOTE_PCT = 48, MD_BLEND_QUOTE_TXT_PCT = 30, MD_BLEND_BULLET_PCT = 30,
    MD_CODE_TOP_PAD = 6, MD_CODE_TOP_PAD_MIN = 4, MD_LIST_LOOSE_CHARS = 48, MD_LIST_LOOSE_WORDS = 6,
    MD_LIST_LOOSE_GAP = 10, MD_LIST_LOOSE_GAP_MIN = 6, MD_LIST_NEXT_WS_CAP = 16,
};

static const f32 MD_BULLET_RAD_MIN   = 2.0f;
static const f32 MD_BULLET_RAD_RATIO = 0.16f;
static const f32 MD_HALF_F32         = 0.5f;
static const i32 kMdHeadAdd[MD_H_MAX_LEVEL + 1] = { 0, 8, 5, 3, 1, 0, 0 };
static const i32 kMdHeadMin[MD_H_MAX_LEVEL + 1] = { 0, 5, 3, 2, 1, 0, 0 };

typedef struct {
    b32     in_fence, auto_detected;
    SynLang lang;
    char    ch;
    i32     len;
    i64     open_line;
} MdFenceState;
typedef struct {
    MdRowKind kind;
    u8        level;
    SynLang   fence_lang;
    i32       marker_len, row_h, pad_top, pad_bot;
} MdLineInfo;
#include "app/note_md_hl.h"

static inline Color md_blend_color(Color a, Color b, i32 pct_b) {
    i32 pa = MD_BLEND_DEN - pct_b;
    return rgba((u8)(((i32)a.r * pa + (i32)b.r * pct_b + MD_BLEND_ROUND) / MD_BLEND_DEN),
                (u8)(((i32)a.g * pa + (i32)b.g * pct_b + MD_BLEND_ROUND) / MD_BLEND_DEN),
                (u8)(((i32)a.b * pa + (i32)b.b * pct_b + MD_BLEND_ROUND) / MD_BLEND_DEN), RGBA_MAX);
}
static inline isize md_skip_spaces(Str s, isize p, i32 max_sp) {
    isize lim = isize_min(s.len, p + (isize)max_sp);
    while (p < lim && s.data[p] == ' ') p++;
    return p;
}
static inline isize md_skip_ws(Str s, isize p) {
    while (p < s.len && (s.data[p] == ' ' || s.data[p] == '\t')) p++;
    return p;
}
static inline i32 md_heading_font_px(i32 fpx, f32 dpi, u8 level) {
    i32 lv = i32_clamp(0, (i32)level, MD_H_MAX_LEVEL);
    return i32_clamp(NE_FONT_PX_MIN, fpx + ((kMdHeadAdd[lv] > 0) ? ui_sc(dpi, (f32)kMdHeadAdd[lv], kMdHeadMin[lv]) : 0), NE_FONT_PX_MAX);
}
static inline i32 md_fence_card_x(Rect text_r, i32 text_pad_x, i32 *out_w) {
    if (out_w) *out_w = i32_max(1, text_r.w - text_pad_x * 2);
    return text_r.x + text_pad_x;
}
#include "app/note_md_table.h"
static inline i32 md_quote_lead_px(u8 level, f32 dpi) {
    i32 bw = ui_sc(dpi, (f32)MD_QUOTE_BAR_W, MD_PAD_XS);
    i32 bg = ui_sc(dpi, (f32)MD_PAD_SM, MD_PAD_XS);
    return i32_clamp(1, (i32)level, MD_QUOTE_MAX_DEPTH) * (bw + bg) + ui_sc(dpi, (f32)MD_CODE_PAD_X, MD_CODE_PAD_MIN);
}

static Rect md_fence_copy_rect(Rect text_r, i32 text_pad_x, i32 row_y, i32 row_h, i32 fpx, f32 dpi) {
    i32 lpx = i32_max(UI_FONT_PX_MIN, fpx - ui_sc(dpi, (f32)MD_PAD_XS, 1));
    i32 px = ui_sc(dpi, (f32)MD_COPY_BTN_PAD_X, MD_COPY_BTN_PAD_MIN), py = ui_sc(dpi, (f32)MD_PAD_XS, 1), mx = ui_sc(dpi, (f32)MD_PAD_MD, MD_PAD_SM);
    i32 bw = os_text_width(OS_FONT_REGULAR, lpx, STR("Copy")) + px * 2;
    i32 bh = i32_min(i32_max(UI_FONT_PX_MIN, row_h - py * 2), os_font_metrics(OS_FONT_REGULAR, lpx).line_height + py * 2);
    i32 cw = 0, cx = md_fence_card_x(text_r, text_pad_x, &cw);
    return rect_make(i32_max(cx + mx, cx + cw - mx - bw), row_y + (row_h - bh) / 2, bw, bh);
}
static Rect md_task_checkbox_rect(i32 base_x, i32 row_y, i32 row_h, u8 level, i32 fpx, f32 dpi) {
    i32 ind = (i32)level * ui_sc(dpi, (f32)MD_LIST_INDENT_UNIT, MD_LIST_INDENT_MIN);
    i32 msz = ui_sc(dpi, (f32)MD_TASK_BOX_MIN, MD_TASK_BOX_MIN);
    i32 sz = i32_clamp(msz, fpx - ui_sc(dpi, (f32)MD_PAD_XS, 1), i32_max(msz, row_h - MD_PAD_SM));
    return rect_make(base_x + ind, row_y + (row_h - sz) / 2, sz, sz);
}

/* ---- Fenced Code Block Parsing, Lookback, Auto-Detection & Copy ---- */
static inline void md_fence_state_reset(MdFenceState *st) {
    mem_zero(st, sizeof(*st));
    st->open_line = IDX_NONE;
}
static b32 md_parse_fence_line(Str line, b32 in_fence, char open_ch, i32 open_len, char *out_ch, i32 *out_len, Str *out_tag) {
    if (out_ch) *out_ch = 0;
    if (out_len) *out_len = 0;
    if (out_tag) *out_tag = STR_EMPTY;
    if (!line.data || line.len < MD_FENCE_MIN_LEN) return 0;
    isize p = md_skip_spaces(line, 0, MD_FENCE_MAX_INDENT);
    if (p >= line.len || (line.data[p] != '`' && line.data[p] != '~')) return 0;
    u8 fc = line.data[p];
    isize f0 = p;
    while (p < line.len && line.data[p] == fc) p++;
    i32 flen = (i32)(p - f0);
    if (flen < MD_FENCE_MIN_LEN) return 0;
    if (in_fence) {
        if ((char)fc != open_ch || flen < open_len) return 0;
        while (p < line.len) {
            u8 c = line.data[p++];
            if (c != ' ' && c != '\t' && c != '\r') return 0;
        }
    } else {
        for (isize k = p; fc == '`' && k < line.len; ++k) {
            if (line.data[k] == '`') return 0;
        }
        p = md_skip_ws(line, p);
        isize t0 = p;
        while (p < line.len && line.data[p] != ' ' && line.data[p] != '\t' && line.data[p] != '\r' &&
               line.data[p] != '{' && line.data[p] != ',' && line.data[p] != ';') p++;
        if (out_tag) *out_tag = str_slice(line, t0, p);
    }
    if (out_ch) *out_ch = (char)fc;
    if (out_len) *out_len = flen;
    return 1;
}
static i32 md_fence_step(MdFenceState *st, Str line, i64 li) {
    char fch = 0;
    i32 flen = 0;
    Str ftag = STR_EMPTY;
    if (!st->in_fence) {
        if (!md_parse_fence_line(line, 0, 0, 0, &fch, &flen, &ftag)) return 0;
        st->in_fence = 1;
        st->ch = fch;
        st->len = flen;
        st->lang = syn_lang_from_tag(ftag);
        st->auto_detected = (ftag.len == 0) ? 1 : 0;
        st->open_line = li;
        return 1;
    }
    if (md_parse_fence_line(line, 1, st->ch, st->len, 0, 0, 0)) {
        md_fence_state_reset(st);
        return 2;
    }
    return 0;
}
static isize md_read_fence_body(const NoteDoc *doc, i64 open_line, char fch, i32 flen, u8 *dst, isize dst_cap, i32 max_lines, u8 *lbuf) {
    i64 total = doc_total_lines(doc);
    isize out_len = 0;
    for (i32 k = 0; k < max_lines && open_line + 1 + (i64)k < total; ++k) {
        i64 lread = doc_read_line(doc, open_line + 1 + (i64)k, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        if (md_parse_fence_line(str_make(lbuf, (isize)lread), 1, fch, flen, 0, 0, 0)) break;
        if (out_len + (isize)lread + (k > 0 ? 1 : 0) > dst_cap) break;
        if (k > 0) dst[out_len++] = '\n';
        if (lread > 0) {
            mem_copy(dst + out_len, lbuf, (usize)lread);
            out_len += (isize)lread;
        }
    }
    return out_len;
}
static SynLang md_detect_fence_lang(const NoteDoc *doc, i64 open_line, char fch, i32 flen) {
    if (!doc || open_line < 0) return SYN_LANG_PLAIN;
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *sample = arena_push_raw(scratch.arena, u8, MD_DETECT_BUF_CAP);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    isize slen = md_read_fence_body(doc, open_line, fch, flen, sample, MD_DETECT_BUF_CAP, MD_DETECT_MAX_LINES, lbuf);
    SynLang lang = (slen > 0) ? syn_detect_lang(str_make(sample, slen)) : SYN_LANG_PLAIN;
    scratch_end(scratch);
    return (lang == SYN_LANG_MARKDOWN) ? SYN_LANG_PLAIN : lang;
}
static void md_scan_fence_state_before(const NoteDoc *doc, i64 top_line, MdFenceState *out) {
    if (!out) return;
    md_fence_state_reset(out);
    if (!doc || top_line <= 0) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    MdFenceState st;
    md_fence_state_reset(&st);
    for (i64 li = i64_max(0, top_line - (i64)MD_FENCE_LOOKBACK_LINES); li < top_line; ++li) {
        (void)md_fence_step(&st, str_make(lbuf, (isize)doc_read_line(doc, li, lbuf, NOTE_LINE_READ_CAP, 0, 0)), li);
    }
    scratch_end(scratch);
    if (st.in_fence && st.lang == SYN_LANG_PLAIN && st.auto_detected && st.open_line >= 0) {
        st.lang = md_detect_fence_lang(doc, st.open_line, st.ch, st.len);
        st.auto_detected = (st.lang != SYN_LANG_PLAIN) ? 1 : 0;
    }
    *out = st;
}
static void md_copy_fenced_block(const NoteDoc *doc, i64 open_line) {
    if (!doc || open_line < 0 || open_line >= doc_total_lines(doc)) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    u8 *lbuf = arena_push_raw(scratch.arena, u8, NOTE_LINE_READ_CAP);
    Str ol = str_make(lbuf, (isize)doc_read_line(doc, open_line, lbuf, NOTE_LINE_READ_CAP, 0, 0));
    char fch = '`';
    i32 flen = MD_FENCE_MIN_LEN;
    (void)md_parse_fence_line(ol, 0, 0, 0, &fch, &flen, 0);
    u8 *out = arena_push_raw(scratch.arena, u8, MD_COPY_BUF_CAP);
    os_clipboard_set(str_make(out, md_read_fence_body(doc, open_line, fch, flen, out, MD_COPY_BUF_CAP, MD_COPY_MAX_LINES, lbuf)));
    scratch_end(scratch);
}

/* ---- Block-Level Markdown Classifier & Wrap ---- */
static b32 md_is_hr_line(Str line) {
    if (!line.data || line.len < MD_HR_MIN_CHARS) return 0;
    isize p = md_skip_spaces(line, 0, MD_FENCE_MAX_INDENT);
    if (p >= line.len || (line.data[p] != '-' && line.data[p] != '*' && line.data[p] != '_')) return 0;
    u8 ch = line.data[p];
    i32 cnt = 0;
    while (p < line.len) {
        u8 c = line.data[p++];
        if (c == ch) cnt++;
        else if (c != ' ' && c != '\t' && c != '\r') return 0;
    }
    return cnt >= MD_HR_MIN_CHARS;
}
static i32 md_task_check_byte(Str line) {
    if (!line.data || line.len <= 0) return IDX_NONE;
    isize p = md_skip_ws(line, 0);
    if (p + 1 >= line.len) return IDX_NONE;
    u8 b = line.data[p];
    if (b == '-' || b == '*' || b == '+') p++;
    else if (ascii_is_digit(b)) {
        isize d0 = p;
        while (p < line.len && ascii_is_digit(line.data[p]) && p - d0 < MD_LIST_ORD_MAX_DIGS) p++;
        if (p >= line.len || (line.data[p] != '.' && line.data[p] != ')')) return IDX_NONE;
        p++;
    } else return IDX_NONE;
    if (p >= line.len || (line.data[p] != ' ' && line.data[p] != '\t')) return IDX_NONE;
    p = md_skip_ws(line, p);
    if (p + MD_TASK_PREFIX_LEN > line.len || line.data[p] != '[' || line.data[p + 2] != ']') return IDX_NONE;
    u8 st = line.data[p + 1];
    if (st != ' ' && st != 'x' && st != 'X') return IDX_NONE;
    if (p + MD_TASK_PREFIX_LEN < line.len &&
        line.data[p + MD_TASK_PREFIX_LEN] != ' ' && line.data[p + MD_TASK_PREFIX_LEN] != '\t') return IDX_NONE;
    return (i32)(p + 1);
}
static Str md_ordered_marker_slice(Str line) {
    if (!line.data || line.len <= 0) return STR_EMPTY;
    isize p = md_skip_ws(line, 0);
    isize d0 = p;
    while (p < line.len && ascii_is_digit(line.data[p]) && p - d0 < MD_LIST_ORD_MAX_DIGS) p++;
    return (p > d0 && p < line.len && (line.data[p] == '.' || line.data[p] == ')'))
               ? str_slice(line, d0, p + 1) : STR_EMPTY;
}
static i32 md_list_text_x(Str line, i32 base_x, u8 kind, u8 level, i32 fpx, f32 dpi) {
    i32 gap_x = ui_sc(dpi, (f32)MD_LIST_GAP_X, MD_PAD_SM);
    if (kind == MD_ROW_TASK_UNCHECKED || kind == MD_ROW_TASK_CHECKED) {
        Rect br = md_task_checkbox_rect(base_x, 0, fpx + MD_PAD_SM, level, fpx, dpi);
        return br.x + br.w + gap_x;
    }
    i32 ind = (i32)level * ui_sc(dpi, (f32)MD_LIST_INDENT_UNIT, MD_LIST_INDENT_MIN);
    Str ord = md_ordered_marker_slice(line);
    i32 mw = (ord.len > 0) ? os_text_width(OS_FONT_BOLD, fpx, ord)
                           : ui_sc(dpi, (f32)MD_BULLET_SLOT_W, MD_BULLET_SLOT_MIN);
    return base_x + ind + mw + gap_x;
}
static MdLineInfo md_classify_line(NoteApp *app, const NoteTab *tab, i64 line_idx, Str line,
                                   b32 is_active, MdFenceState *io_fs, i32 lh, i32 fpx, f32 dpi, i32 wrap_w) {
    const NoteDoc *doc = tab ? &tab->doc : 0;
    MdLineInfo info;
    mem_zero(&info, sizeof(info));
    info.kind = MD_ROW_RAW;
    info.row_h = lh;
    SynLang prev_lang = io_fs->lang;
    i32 fstep = md_fence_step(io_fs, line, line_idx);
    if (fstep == 1) {
        if (io_fs->lang == SYN_LANG_PLAIN && io_fs->auto_detected) {
            io_fs->lang = md_detect_fence_lang(doc, line_idx, io_fs->ch, io_fs->len);
            io_fs->auto_detected = (io_fs->lang != SYN_LANG_PLAIN) ? 1 : 0;
        }
        info.fence_lang = io_fs->lang;
        if (!is_active) {
            info.kind = MD_ROW_FENCE_OPEN;
            info.row_h = i32_max(lh, ui_sc(dpi, (f32)MD_CODE_HDR_MIN_H, MD_CODE_HDR_MIN_H));
        }
        return info;
    }
    if (fstep == 2 || io_fs->in_fence) {
        info.fence_lang = (fstep == 2) ? prev_lang : io_fs->lang;
        info.level = (fstep != 2 && io_fs->auto_detected) ? 1u : 0u;
        if (!is_active) {
            info.kind = (fstep == 2) ? MD_ROW_FENCE_CLOSE : MD_ROW_FENCE_BODY;
            if (info.kind == MD_ROW_FENCE_BODY && io_fs->open_line >= 0 && line_idx == io_fs->open_line + 1) {
                info.pad_top = ui_sc(dpi, (f32)MD_CODE_TOP_PAD, MD_CODE_TOP_PAD_MIN);
            }
        }
        return info;
    }
    if (md_tbl_classify_line(tab, line_idx, line, is_active, lh, dpi, &info)) return info;
    Str img_alt = STR_EMPTY, img_path = STR_EMPTY;
    if (md_parse_image_line(line, &img_alt, &img_path)) {
        b32 keep_img = !is_active;
        if (!keep_img && tab) {
            i64 slo = 0, shi = 0;
            b32 hsel = doc_sel_range(&tab->doc, &slo, &shi);
            if (tab->selecting_text && tab->selecting_dragged) {
                keep_img = 1;
            } else if (hsel) {
                i64 ls = 0, le = 0;
                doc_line_bounds(&tab->doc, line_idx, &ls, &le, 0);
                if (slo < ls || shi > le) keep_img = 1;
            }
        }
        if (keep_img) {
            info.kind = MD_ROW_IMAGE;
            info.row_h = md_image_row_height(app, tab, img_alt, img_path, lh, fpx, dpi, wrap_w);
            return info;
        }
    }
    if (is_active) return info;
    if (md_is_hr_line(line)) {
        info.kind = MD_ROW_HR;
        return info;
    }
    isize p = md_skip_spaces(line, 0, MD_FENCE_MAX_INDENT);
    if (p < line.len && line.data[p] == '#') {
        isize hp = p;
        while (hp < line.len && line.data[hp] == '#' && hp - p < MD_H_MAX_LEVEL) hp++;
        i32 lvl = (i32)(hp - p);
        if (lvl > 0 && (hp == line.len || line.data[hp] == ' ' || line.data[hp] == '\t')) {
            i32 hpx = md_heading_font_px(fpx, dpi, (u8)lvl), extra = (lvl <= MD_H_RULE_LEVEL) ? ui_sc(dpi, (f32)MD_PAD_SM, MD_PAD_XS) : 0;
            info.kind = MD_ROW_HEADING;
            info.level = (u8)lvl;
            info.marker_len = (i32)md_skip_ws(line, hp);
            info.row_h = os_font_metrics(OS_FONT_BOLD, hpx).line_height + editor_line_pad_y(app) + extra;
            return info;
        }
    }
    if (p < line.len && line.data[p] == '>') {
        i32 depth = 0;
        isize qp = p;
        while (qp < line.len && line.data[qp] == '>' && depth < MD_QUOTE_MAX_DEPTH) {
            qp++;
            depth++;
            if (qp < line.len && line.data[qp] == ' ') qp++;
        }
        info.kind = MD_ROW_QUOTE;
        info.level = (u8)depth;
        info.marker_len = (i32)qp;
        return info;
    }
    isize lp = 0;
    i32 ind_sp = 0;
    while (lp < line.len && (line.data[lp] == ' ' || line.data[lp] == '\t')) ind_sp += (line.data[lp++] == '\t') ? MD_LIST_TAB_SPACES : 1;
    u8 ind_lv = (u8)i32_min(MD_LIST_MAX_INDENT_LV, ind_sp / 2);
    i32 chk_b = md_task_check_byte(line);
    if (chk_b != IDX_NONE) {
        isize ac = (isize)chk_b + 2;
        if (ac < line.len && (line.data[ac] == ' ' || line.data[ac] == '\t')) ac++;
        info.kind = (line.data[chk_b] == ' ') ? MD_ROW_TASK_UNCHECKED : MD_ROW_TASK_CHECKED;
        info.level = ind_lv;
        info.marker_len = (i32)ac;
        return info;
    }
    Str ord = md_ordered_marker_slice(line);
    isize lmp = (lp + 1 < line.len && (line.data[lp] == '-' || line.data[lp] == '*' || line.data[lp] == '+') &&
                 (line.data[lp + 1] == ' ' || line.data[lp + 1] == '\t'))
                    ? (lp + 1)
                    : ((ord.len > 0) ? ((isize)(ord.data - line.data) + ord.len) : IDX_NONE);
    if (lmp != IDX_NONE && lmp < line.len && (line.data[lmp] == ' ' || line.data[lmp] == '\t')) {
        info.kind = MD_ROW_LIST;
        info.level = ind_lv;
        info.marker_len = (i32)md_skip_ws(line, lmp);
        return info;
    }
    info.kind = MD_ROW_PARAGRAPH;
    return info;
}
static i32 md_wrap_line_segs(Str line, const MdLineInfo *info, b32 word_wrap, i32 fpx, f32 dpi,
                             i32 eff_tab_w, i32 wrap_w, NoteWrapSeg *segs, i32 max_segs) {
    b32 fixed = (info->kind == MD_ROW_FENCE_OPEN || info->kind == MD_ROW_FENCE_CLOSE || info->kind == MD_ROW_HR ||
                 info->kind == MD_ROW_IMAGE || info->kind == MD_ROW_TABLE_HDR || info->kind == MD_ROW_TABLE_SEP ||
                 info->kind == MD_ROW_TABLE_ROW);
    if (!word_wrap || fixed) {
        segs[0].start = fixed ? 0 : info->marker_len;
        segs[0].end = (i32)line.len;
        segs[0].width_px = 0;
        return 1;
    }
    if (info->kind == MD_ROW_RAW || info->kind == MD_ROW_FENCE_BODY) {
        b32 is_code = (info->kind == MD_ROW_FENCE_BODY);
        i32 pad = is_code ? (ui_sc(dpi, (f32)MD_CODE_PAD_X, MD_CODE_PAD_MIN) * 2) : 0;
        return note_wrap_line(line, is_code ? OS_FONT_CODE : OS_FONT_MONO, fpx, eff_tab_w, i32_max(NE_WRAP_MIN_W, wrap_w - pad), segs, max_segs);
    }
    OS_FontStyle st = (info->kind == MD_ROW_HEADING) ? OS_FONT_BOLD : OS_FONT_REGULAR;
    i32 use_px = (info->kind == MD_ROW_HEADING) ? md_heading_font_px(fpx, dpi, info->level) : fpx;
    i32 lead = (info->kind == MD_ROW_QUOTE) ? md_quote_lead_px(info->level, dpi)
             : ((info->kind == MD_ROW_LIST || info->kind == MD_ROW_TASK_UNCHECKED || info->kind == MD_ROW_TASK_CHECKED)
                    ? md_list_text_x(line, 0, info->kind, info->level, fpx, dpi) : 0);
    i32 nseg = note_wrap_line(str_slice(line, info->marker_len, line.len), st, use_px, eff_tab_w, i32_max(NE_WRAP_MIN_W, wrap_w - lead), segs, max_segs);
    for (i32 i = 0; i < nseg; ++i) {
        segs[i].start += info->marker_len;
        segs[i].end += info->marker_len;
    }
    return nseg;
}

static b32 md_list_needs_loose_gap(const NoteDoc *doc, i64 line_idx, Str line, i32 marker_len, i32 nseg) {
    if (!doc || line_idx + 1 >= doc_total_lines(doc)) return 0;
    i64 ns = 0, ne = 0;
    doc_line_bounds(doc, line_idx + 1, &ns, &ne, 0);
    if (ne <= ns) return 0;
    if (ne - ns <= MD_LIST_NEXT_WS_CAP) {
        u8 nb[MD_LIST_NEXT_WS_CAP];
        i64 got = doc_read_bytes(doc, ns, nb, ne - ns), i = 0;
        while (i < got && (nb[i] == ' ' || nb[i] == '\t' || nb[i] == '\r')) i++;
        if (i >= got) return 0;
    }
    if (nseg > 1) return 1;
    Str body = str_trim(str_slice(line, marker_len, line.len));
    if (body.len > MD_LIST_LOOSE_CHARS) return 1;
    i32 words = 0, in_w = 0;
    for (isize i = 0; i < body.len; ++i) {
        b32 ws = (body.data[i] == ' ' || body.data[i] == '\t');
        if (!ws && !in_w) words++;
        in_w = !ws;
    }
    return (words > MD_LIST_LOOSE_WORDS) ? 1 : 0;
}

/* ---- Inline Rich Prose Parser & Renderer ---- */
static inline b32 md_is_esc_punct(u8 c) { return c == '*' || c == '_' || c == '`' || c == '~' || c == '[' || c == ']' || c == '\\'; }
static isize md_find_closing_delim(Str s, isize from, u8 ch, i32 count, b32 word_boundary) {
    for (isize i = from; i + (isize)count <= s.len; ++i) {
        if (s.data[i] == '\\' && i + 1 < s.len) {
            i++;
            continue;
        }
        i32 k = 0;
        while (k < count && s.data[i + k] == ch) k++;
        if (k < count || i == from || (ch == '*' && s.data[i - 1] == ' ')) continue;
        if (word_boundary && i + (isize)count < s.len && ascii_is_alnum(s.data[i + count])) continue;
        return i;
    }
    return IDX_NONE;
}
static b32 md_try_parse_link(Str s, isize pos, Str *out_label, Str *out_url, isize *out_next) {
    if (pos >= s.len || s.data[pos] != '[') return 0;
    isize rb = IDX_NONE;
    for (isize i = pos + 1; i < s.len && rb == IDX_NONE; ++i) {
        if (s.data[i] == '\\' && i + 1 < s.len) i++;
        else if (s.data[i] == '[') return 0;
        else if (s.data[i] == ']') rb = i;
    }
    if (rb == IDX_NONE || rb <= pos + 1 || rb + 2 >= s.len || s.data[rb + 1] != '(') return 0;
    isize rp = IDX_NONE;
    for (isize i = rb + 2; i < s.len && rp == IDX_NONE; ++i) {
        if (s.data[i] == ')') rp = i;
    }
    if (rp == IDX_NONE || rp <= rb + 2) return 0;
    *out_label = str_slice(s, pos + 1, rb);
    *out_url = str_slice(s, rb + 2, rp);
    *out_next = rp + 1;
    return 1;
}

static inline void md_emit_piece(SwCanvas *c, OS_FontStyle style, i32 px, i32 *io_pen, u32 *io_prev,
                                 i32 y, Str s, Color col, TextDeco deco, b32 has_bg, u32 bg_px) {
    if (c) (void)draw_text_pen_26_6(c, style, px, io_pen, io_prev, y, s, col, deco, has_bg, bg_px);
    else {
        *io_pen += os_text_width(style, px, s) << OS_FONT_ADV_SHIFT;
        *io_prev = 0u;
    }
}

static void md_emit_valid_run(SwCanvas *c, OS_FontStyle style, i32 px, i32 *io_pen, u32 *io_prev,
                              i32 y, Str text, Color col, TextDeco deco, b32 has_bg, u32 bg_px, i32 tab_w, i32 base_26_6) {
    if (text.len <= 0) return;
    i32 sp_adv = note_space_adv_26_6(os_font_page(style, px), style, px);
    isize pos = 0;
    while (pos < text.len) {
        u8 b = text.data[pos];
        if (b == '\t') {
            *io_pen += note_tab_advance_26_6(*io_pen - base_26_6, sp_adv, tab_w);
            *io_prev = 0u;
            pos++;
            continue;
        }
        if (b < NE_ASCII_CTRL_MAX || b == NE_ASCII_DEL ||
            (b >= UTF8_ASCII_LIMIT && editor_utf8_strict_len(text.data + pos, text.data + text.len, 0) <= 0)) {
            md_emit_piece(c, style, px, io_pen, io_prev, y, (b >= UTF8_ASCII_LIMIT) ? STR("\xEF\xBF\xBD") : STR("\xC2\xB7"), col, deco, has_bg, bg_px);
            *io_prev = 0u;
            pos++;
            continue;
        }
        isize r0 = pos;
        while (pos < text.len) {
            u8 ch = text.data[pos];
            if (ch < NE_ASCII_CTRL_MAX || ch == NE_ASCII_DEL) break;
            i32 step = (ch >= UTF8_ASCII_LIMIT) ? editor_utf8_strict_len(text.data + pos, text.data + text.len, 0) : 1;
            if (step <= 0) break;
            pos += step;
        }
        if (pos > r0) md_emit_piece(c, style, px, io_pen, io_prev, y, str_slice(text, r0, pos), col, deco, has_bg, bg_px);
    }
}

static inline void md_run_or_hit(SwCanvas *c, OS_FontStyle style, i32 px, i32 *io_pen, u32 *io_prev,
                                 i32 y, Str seg, isize r0, isize r1, Color col, TextDeco deco,
                                 b32 has_bg, u32 bg_px, i32 tab_w, i32 base_26_6, MdLinkHit *out_link) {
    if (out_link && out_link->want_offset) {
        (void)md_hit_valid_run(seg, r0, r1, style, px, tab_w, base_26_6, io_pen, out_link);
        *io_prev = 0u;
    } else if (out_link && out_link->span_q.active) {
        md_hl_span_valid_run(seg, r0, r1, style, px, tab_w, base_26_6, io_pen, &out_link->span_q);
        *io_prev = 0u;
    } else {
        md_emit_valid_run(c, style, px, io_pen, io_prev, y, str_slice(seg, r0, r1), col, deco, has_bg, bg_px, tab_w, base_26_6);
    }
}

static i32 md_draw_inline_runs(SwCanvas *c, const ThemePalette *th, Str seg, i32 base_x, i32 text_y,
                               i32 row_y, i32 row_h, OS_FontStyle base_style, i32 px, f32 dpi, i32 tab_w,
                               Color base_col, TextDeco base_deco, b32 has_bg, u32 bg_px, const OS_Input *inp, MdLinkHit *out_link) {
    if (!seg.data || seg.len <= 0) {
        if (out_link && out_link->span_q.active) {
            md_hl_span_mark_pt(&out_link->span_q, 0, base_x * (1 << OS_FONT_ADV_SHIFT), 1, 1);
        }
        return base_x;
    }
    i32 base_26_6 = base_x * (1 << OS_FONT_ADV_SHIFT), pen_26_6 = base_26_6;
    u32 prev_cp = 0u;
    isize pos = 0;
    Color pill_bg = th ? md_blend_color(th->bar_bg, th->hover_bg, MD_BLEND_PILL_PCT) : rgba(0, 0, 0, 0);
    i32 pill_px = i32_max(NE_FONT_PX_MIN, px - ui_sc(dpi, 1.0f, 1));
    OS_FontMetrics pfm = os_font_metrics(OS_FONT_CODE, pill_px);
    i32 ppx = ui_sc(dpi, (f32)MD_PAD_SM, MD_PAD_XS), ppy = ui_sc(dpi, 1.0f, 1);
    MdSpanQuery *sq = (out_link && out_link->span_q.active) ? &out_link->span_q : 0;

    for (i32 step = 0; step < MD_INLINE_MAX_STEPS && pos < seg.len; ++step) {
        if (out_link && out_link->want_offset && out_link->found_offset) break;
        if (sq && sq->has_lo && sq->has_hi) break;
        isize prev_pos = pos;
        u8 ch = seg.data[pos];
        if (ch == '\\' && pos + 1 < seg.len && md_is_esc_punct(seg.data[pos + 1])) {
            md_run_or_hit(c, base_style, px, &pen_26_6, &prev_cp, text_y, seg, pos + 1, pos + 2, base_col, base_deco, has_bg, bg_px, tab_w, base_26_6, out_link);
            pos += 2;
            continue;
        }
        if (ch == '`') {
            isize end_bt = IDX_NONE;
            for (isize k = pos + 1; k < seg.len && end_bt == IDX_NONE; ++k) {
                if (seg.data[k] == '`') end_bt = k;
            }
            if (end_bt != IDX_NONE && end_bt > pos + 1) {
                Str code = str_slice(seg, pos + 1, end_bt);
                i32 x0 = (pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT, ph = i32_min(row_h, pfm.line_height + ppy * 2), py = row_y + (row_h - ph) / 2;
                if (sq) md_hl_span_mark_pt(sq, pos, pen_26_6, 1, 1);
                b32 pill_hl = 0;
                if (c && th) {
                    Rect pr = rect_make(x0, py, os_text_width(OS_FONT_CODE, pill_px, code) + ppx * 2, ph);
                    draw_rect_fill(c, pr, pill_bg);
                    if (out_link && out_link->hls && out_link->hl_count > 0) {
                        pill_hl = md_hl_draw_in_clip(c, rect_pad(pr, 1), out_link->hls, out_link->hl_count);
                    }
                    draw_rect_outline(c, pr, th->bar_border, 1);
                }
                pen_26_6 = (x0 + ppx) * (1 << OS_FONT_ADV_SHIFT);
                prev_cp = 0u;
                if (out_link && out_link->want_offset && out_link->target_x_26_6 < pen_26_6 && md_hit_finish(out_link, pos + 1)) break;
                md_run_or_hit(c, OS_FONT_CODE, pill_px, &pen_26_6, &prev_cp, py + (ph - pfm.line_height) / 2, seg, pos + 1, end_bt, th ? th->syn[SYN_STRING] : base_col, base_deco, !pill_hl, color_pack_xrgb(pill_bg), tab_w, base_26_6, out_link);
                if (out_link && out_link->want_offset && out_link->found_offset) break;
                pen_26_6 += ppx << OS_FONT_ADV_SHIFT;
                prev_cp = 0u;
                if (sq) md_hl_span_mark_pt(sq, end_bt + 1, pen_26_6, 0, 1);
                if (out_link && out_link->want_offset && out_link->target_x_26_6 < pen_26_6 && md_hit_finish(out_link, end_bt)) break;
                pos = end_bt + 1;
                continue;
            }
        }
        if (ch == '[') {
            Str label = STR_EMPTY, url = STR_EMPTY;
            isize next_p = pos;
            if (md_try_parse_link(seg, pos, &label, &url, &next_p)) {
                i32 lx0 = (pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
                md_run_or_hit(c, base_style, px, &pen_26_6, &prev_cp, text_y, seg, pos + 1, pos + 1 + label.len, th ? th->accent_bg : base_col, base_deco | DECO_UNDERLINE, has_bg, bg_px, tab_w, base_26_6, out_link);
                i32 lx1 = (pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
                if (sq && !sq->has_lo && sq->q_lo < next_p) {
                    sq->x0 = (sq->q_hi <= next_p) ? lx0 : lx1;
                    sq->has_lo = 1;
                    if (sq->q_hi <= next_p) {
                        sq->x1 = lx1;
                        sq->has_hi = 1;
                    }
                } else if (sq) {
                    md_hl_span_mark_pt(sq, next_p, pen_26_6, 0, 1);
                }
                Rect lr = rect_make(lx0, row_y, lx1 - lx0, row_h);
                if (inp && out_link && !out_link->hit && lx1 > lx0 && ui_region_contains(lr, inp->mouse_x, inp->mouse_y)) {
                    out_link->hit = 1;
                    out_link->url = url;
                    out_link->rect = lr;
                }
                pos = next_p;
                continue;
            }
        }
        if (ch == '~' && pos + 1 < seg.len && seg.data[pos + 1] == '~') {
            isize end_st = md_find_closing_delim(seg, pos + 2, '~', 2, 0);
            if (end_st != IDX_NONE) {
                md_run_or_hit(c, base_style, px, &pen_26_6, &prev_cp, text_y, seg, pos + 2, end_st, th ? th->muted_text : base_col, base_deco | DECO_STRIKETHROUGH, has_bg, bg_px, tab_w, base_26_6, out_link);
                pos = end_st + 2;
                continue;
            }
        }
        if ((ch == '*' || ch == '_') && (ch != '_' || pos == 0 || !ascii_is_alnum(seg.data[pos - 1]))) {
            i32 rd = 1;
            while (rd < MD_INLINE_DELIM_TRIPLE && pos + (isize)rd < seg.len && seg.data[pos + rd] == ch) rd++;
            if (pos + (isize)rd < seg.len && seg.data[pos + rd] != ' ') {
                isize ed = md_find_closing_delim(seg, pos + (isize)rd, ch, rd, ch == '_');
                if (ed != IDX_NONE) {
                    OS_FontStyle st = (rd >= 2) ? OS_FONT_BOLD : base_style;
                    Color col = (rd == 1 || rd == MD_INLINE_DELIM_TRIPLE) ? (th ? th->syn[SYN_TYPE] : base_col) : base_col;
                    md_run_or_hit(c, st, px, &pen_26_6, &prev_cp, text_y, seg, pos + (isize)rd, ed, col, base_deco, has_bg, bg_px, tab_w, base_26_6, out_link);
                    pos = ed + (isize)rd;
                    continue;
                }
            }
        }
        isize r0 = pos++;
        while (pos < seg.len && !md_is_esc_punct(seg.data[pos])) pos++;
        md_run_or_hit(c, base_style, px, &pen_26_6, &prev_cp, text_y, seg, r0, pos, base_col, base_deco, has_bg, bg_px, tab_w, base_26_6, out_link);
        if (pos <= prev_pos) pos = prev_pos + 1;
    }
    if (sq) md_hl_span_mark_pt(sq, seg.len, pen_26_6, 1, 1);
    if (out_link && out_link->want_offset && !out_link->found_offset) (void)md_hit_finish(out_link, seg.len);
    return (pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
}

/* ---- Interactive WYSIWYG Actions (Copy, Checkbox Toggle, Ctrl+Click Link) ---- */
static b32 md_toggle_task_checkbox(NoteTab *tab, i64 check_off, b32 is_checked, f64 now_sec) {
    if (!tab || check_off < 0 || check_off >= tab->doc.total_bytes) return 0;
    i64 sc = tab->doc.cursor, sa = tab->doc.sel_anchor;
    b32 ss = tab->doc.has_sel;
    tab->doc.sel_anchor = check_off;
    tab->doc.cursor = check_off + 1;
    tab->doc.has_sel = 1;
    b32 ok = doc_insert_text(&tab->doc, is_checked ? STR(" ") : STR("x"), now_sec, 0);
    tab->doc.cursor = sc;
    tab->doc.sel_anchor = sa;
    tab->doc.has_sel = ss;
    if (ok && tab->is_scratch && tab->scratch_dirty_since == 0.0) tab->scratch_dirty_since = now_sec;
    return ok;
}
static void md_row_inline_layout(const VisRowInfo *vr, Str lstr, Rect text_r, i32 base_x, i32 text_pad_x,
                                 i32 hscroll, i32 fpx, f32 dpi, i32 *out_x, OS_FontStyle *out_st, i32 *out_px) {
    *out_x = base_x;
    *out_st = (vr->md_kind == MD_ROW_HEADING) ? OS_FONT_BOLD : OS_FONT_REGULAR;
    *out_px = (vr->md_kind == MD_ROW_HEADING) ? md_heading_font_px(fpx, dpi, vr->md_level) : fpx;
    if (vr->md_kind == MD_ROW_QUOTE) *out_x = md_fence_card_x(text_r, text_pad_x, 0) + md_quote_lead_px(vr->md_level, dpi) - hscroll;
    else if (vr->md_kind == MD_ROW_LIST || vr->md_kind == MD_ROW_TASK_UNCHECKED || vr->md_kind == MD_ROW_TASK_CHECKED) {
        *out_x = md_list_text_x(lstr, base_x, vr->md_kind, vr->md_level, fpx, dpi);
    }
}

static i64 md_hit_doc_offset(const VisRowInfo *vr, Str lstr, i32 mouse_x, const EditorHitCtx *hc) {
    if (vr->md_kind == MD_ROW_FENCE_BODY) {
        i32 card_x = md_fence_card_x(hc->text_r, hc->text_pad_x, 0);
        i32 code_x = card_x + ui_sc(hc->dpi, (f32)MD_CODE_PAD_X, MD_CODE_PAD_MIN) - hc->hscroll;
        isize b = note_byte_from_x_px(lstr, vr->seg_start, vr->seg_end,
                                      mouse_x - code_x, OS_FONT_CODE, hc->fpx, hc->eff_tab_w);
        return vr->line_doc_start + (i64)b;
    }
    if (vr->md_kind == MD_ROW_RAW || vr->md_kind == MD_ROW_HR || vr->md_kind == MD_ROW_IMAGE ||
        vr->md_kind == MD_ROW_FENCE_OPEN || vr->md_kind == MD_ROW_FENCE_CLOSE ||
        vr->md_kind == MD_ROW_TABLE_HDR || vr->md_kind == MD_ROW_TABLE_SEP || vr->md_kind == MD_ROW_TABLE_ROW) {
        isize b = note_byte_from_x_px(lstr, vr->seg_start, vr->seg_end,
                                      mouse_x - hc->base_x, OS_FONT_MONO, hc->fpx, hc->eff_tab_w);
        return vr->line_doc_start + (i64)b;
    }
    i32 tx = hc->base_x;
    i32 use_px = hc->fpx;
    OS_FontStyle st = OS_FONT_REGULAR;
    md_row_inline_layout(vr, lstr, hc->text_r, hc->base_x, hc->text_pad_x, hc->hscroll, hc->fpx, hc->dpi, &tx, &st, &use_px);
    if (mouse_x <= tx) return vr->line_doc_start + (i64)vr->seg_start;
    MdLinkHit q;
    mem_zero(&q, sizeof(q));
    q.want_offset = 1;
    q.target_x_26_6 = mouse_x * (1 << OS_FONT_ADV_SHIFT);
    (void)md_draw_inline_runs(0, 0, str_slice(lstr, vr->seg_start, vr->seg_end),
                              tx, vr->y, vr->y, vr->row_h, st, use_px, hc->dpi, hc->eff_tab_w,
                              rgba(0, 0, 0, 0), DECO_NONE, 0, 0u, 0, &q);
    return vr->line_doc_start + (i64)vr->seg_start + (i64)q.hit_byte;
}
static b32 md_handle_interactions(NoteUi *ui, NoteTab *tab, VisRowInfo *rows, const Str *row_lines, i32 row_count,
                                  Rect text_r, i32 base_x, i32 text_pad_x, i32 fpx, f32 dpi, i32 eff_tab_w) {
    NoteApp *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    b32 clicked = inp->btn_pressed[OS_MBTN_LEFT];
    i32 hscroll = app->word_wrap ? 0 : tab->scroll_x;
    for (i32 ri = 0; ri < row_count; ++ri) {
        VisRowInfo *vr = &rows[ri];
        if (inp->mouse_y < vr->y || inp->mouse_y >= vr->y + vr->row_h) continue;
        if (vr->md_kind == MD_ROW_TABLE_HDR || vr->md_kind == MD_ROW_TABLE_SEP || vr->md_kind == MD_ROW_TABLE_ROW) {
            i32 cw = 0, cx = md_fence_card_x(text_r, text_pad_x, &cw);
            return md_tbl_handle_mouse(ui, tab, vr, row_lines[ri], cx, cw, fpx, dpi, clicked);
        }
        if (clicked && md_tbl_is_active(tab)) md_tbl_commit_and_exit(app, tab, ui->now_sec);
        if (vr->md_kind == MD_ROW_IMAGE) {
            i32 cw = 0, cx = md_fence_card_x(text_r, text_pad_x, &cw);
            return md_image_handle_hover_and_click(ui, tab, vr, row_lines[ri], cx, cw, fpx, dpi, clicked);
        }
        if (vr->md_kind == MD_ROW_FENCE_OPEN) {
            if (ui_region_contains(md_fence_copy_rect(text_r, text_pad_x, vr->y, vr->row_h, fpx, dpi), inp->mouse_x, inp->mouse_y)) {
                if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
                if (clicked) {
                    md_copy_fenced_block(&tab->doc, vr->line_idx);
                    note_app_set_status(app, "Copied code block");
                    *ui->f.needs_redraw = 1;
                    return 1;
                }
            }
            return 0;
        }
        i32 chk_b = md_task_check_byte(row_lines[ri]);
        if (chk_b != IDX_NONE) {
            Rect hit_r = {0};
            b32 chk_ok = 0;
            if ((vr->md_kind == MD_ROW_TASK_UNCHECKED || vr->md_kind == MD_ROW_TASK_CHECKED) && vr->subrow == 0) {
                i32 cy = vr->y + vr->md_pad_top, ch = i32_max(1, vr->row_h - vr->md_pad_top - vr->md_pad_bot);
                Rect box_r = md_task_checkbox_rect(base_x, cy, ch, vr->md_level, fpx, dpi);
                hit_r = rect_make(box_r.x - MD_PAD_XS, box_r.y - MD_PAD_XS, box_r.w + MD_PAD_XS * 2, box_r.h + MD_PAD_XS * 2);
                chk_ok = 1;
            } else if (vr->md_kind == MD_ROW_RAW && chk_b - 1 >= vr->seg_start && chk_b + 2 <= vr->seg_end) {
                MdFenceState hfs;
                md_scan_fence_state_before(&tab->doc, vr->line_idx, &hfs);
                if (!hfs.in_fence) {
                    i32 x0 = base_x + note_measure_span_px(row_lines[ri], vr->seg_start, chk_b - 1, 0, OS_FONT_MONO, fpx, eff_tab_w);
                    i32 x1 = base_x + note_measure_span_px(row_lines[ri], vr->seg_start, chk_b + 2, 0, OS_FONT_MONO, fpx, eff_tab_w);
                    hit_r = rect_make(x0 - MD_PAD_XS, vr->y, i32_max(1, x1 - x0) + MD_PAD_XS * 2, vr->row_h);
                    chk_ok = 1;
                }
            }
            if (chk_ok && ui_region_contains(hit_r, inp->mouse_x, inp->mouse_y)) {
                if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
                if (clicked) {
                    b32 was_chk = (row_lines[ri].data[chk_b] != ' ');
                    if (md_toggle_task_checkbox(tab, vr->line_doc_start + (i64)chk_b, was_chk, ui->now_sec)) {
                        row_lines[ri].data[chk_b] = was_chk ? (u8)' ' : (u8)'x';
                        if (vr->md_kind != MD_ROW_RAW) vr->md_kind = was_chk ? MD_ROW_TASK_UNCHECKED : MD_ROW_TASK_CHECKED;
                        *ui->f.needs_redraw = 1;
                    }
                    return 1;
                }
            }
        }
        if (vr->md_kind != MD_ROW_RAW && vr->md_kind != MD_ROW_HR &&
            vr->md_kind != MD_ROW_FENCE_BODY && vr->md_kind != MD_ROW_FENCE_CLOSE && vr->md_kind != MD_ROW_IMAGE) {
            i32 tx = 0, use_px = fpx;
            OS_FontStyle st = OS_FONT_REGULAR;
            md_row_inline_layout(vr, row_lines[ri], text_r, base_x, text_pad_x, hscroll, fpx, dpi, &tx, &st, &use_px);
            MdLinkHit lh_hit = {0};
            i32 cy = vr->y + vr->md_pad_top, ch = i32_max(1, vr->row_h - vr->md_pad_top - vr->md_pad_bot);
            (void)md_draw_inline_runs(0, ui->th, str_slice(row_lines[ri], vr->seg_start, vr->seg_end),
                                      tx, cy, cy, ch, st, use_px, dpi, eff_tab_w, ui->th->text, DECO_NONE, 0, 0u, inp, &lh_hit);
            if (lh_hit.hit) {
                char *tbuf = arena_push_raw(&app->frame, char, NOTE_TIP_CAP);
                if (note_links_format_tooltip(app, tab, lh_hit.url, tbuf, NOTE_TIP_CAP)) {
                    note_links_set_hover_tip(ui, lh_hit.rect, str_from_cstr(tbuf), 1);
                }
                if ((inp->mods & OS_MOD_CTRL) != 0u) {
                    if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
                    if (clicked) {
                        (void)note_links_open_target(app, tab, lh_hit.url);
                        *ui->f.needs_redraw = 1;
                        return 1;
                    }
                }
            }
        }
        break;
    }
    if (clicked && md_tbl_is_active(tab)) md_tbl_commit_and_exit(app, tab, ui->now_sec);
    return 0;
}

/* ---- WYSIWYG Row Renderer ---- */
static inline void md_draw_card_strip(SwCanvas *c, i32 x, i32 y, i32 w, i32 h, Color bg, Color border, b32 draw_top, b32 draw_bot) {
    draw_rect_fill(c, rect_make(x, y, w, h), bg);
    if (draw_top) draw_rect_fill(c, rect_make(x, y, w, 1), border);
    draw_rect_fill(c, rect_make(x, y, 1, h), border);
    draw_rect_fill(c, rect_make(x + w - 1, y, 1, h), border);
    if (draw_bot) draw_rect_fill(c, rect_make(x, y + h - 1, w, 1), border);
}

static i32 md_draw_code_text_row(SwCanvas *c, const ThemePalette *th, Str line, i32 seg_start, i32 seg_end,
                                 i32 base_x, i32 row_y, i32 lh, i32 fpx, f32 dpi, i32 tab_w, b32 show_ws,
                                 const SynSpan *spans, i32 span_count, i32 syn_base_off, b32 is_last_subrow,
                                 NoteEol eol, b32 has_bg, u32 bg_px) {
    const OS_FontPage *pg = os_font_page(OS_FONT_CODE, fpx);
    OS_FontMetrics cfm = pg ? pg->metrics : os_font_metrics(OS_FONT_CODE, fpx);
    i32 text_y = row_y + (lh - cfm.line_height) / 2, sp_adv = note_space_adv_26_6(pg, OS_FONT_CODE, fpx);
    i32 span_i = 0, base_26_6 = base_x * (1 << OS_FONT_ADV_SHIFT), pen_26_6 = base_26_6, pos = seg_start;
    u32 prev_cp = 0u;
    while (pos < seg_end) {
        i32 abs_p = syn_base_off + pos, lim = seg_end;
        while (span_i < span_count && spans[span_i].end <= abs_p) span_i++;
        Color col = th->text;
        if (span_i < span_count) {
            if (abs_p >= spans[span_i].start && abs_p < spans[span_i].end) {
                col = (spans[span_i].kind < SYN_KIND_COUNT) ? th->syn[spans[span_i].kind] : th->text;
                lim = i32_min(lim, spans[span_i].end - syn_base_off);
            } else if (spans[span_i].start > abs_p) lim = i32_min(lim, spans[span_i].start - syn_base_off);
        }
        if (lim <= pos) lim = pos + 1;
        if (show_ws && (line.data[pos] == '\t' || line.data[pos] == ' ')) {
            u8 b = line.data[pos++];
            i32 px0 = (pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
            pen_26_6 += (b == '\t') ? note_tab_advance_26_6(pen_26_6 - base_26_6, sp_adv, tab_w) : sp_adv;
            i32 pw = i32_max(1, ((pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT) - px0);
            if (b == '\t') editor_draw_ws_tab(c, px0, row_y, pw, lh, dpi, th->ws_glyph);
            else editor_draw_ws_space(c, px0, row_y, pw, lh, dpi, th->ws_glyph);
            prev_cp = (b == ' ') ? (u32)ASCII_SPACE : 0u;
            continue;
        }
        i32 r0 = pos;
        if (show_ws) {
            while (pos < lim && line.data[pos] != ' ' && line.data[pos] != '\t') pos++;
        } else pos = lim;
        md_emit_valid_run(c, OS_FONT_CODE, fpx, &pen_26_6, &prev_cp, text_y, str_slice(line, r0, pos), col, DECO_NONE, has_bg, bg_px, tab_w, base_26_6);
    }
    i32 end_x = (pen_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
    if (show_ws && is_last_subrow) {
        Str em = (eol == NOTE_EOL_CRLF) ? STR("CRLF") : ((eol == NOTE_EOL_CR) ? STR("CR") : STR("LF"));
        i32 epx = i32_max(UI_FONT_PX_MIN, fpx - ui_sc(dpi, (f32)NE_EOL_FONT_SUB, NE_EOL_FONT_SUB));
        i32 ex = end_x + ui_sc(dpi, (f32)NE_EOL_GAP_X, NE_EOL_GAP_X);
        end_x = ex + draw_text(c, OS_FONT_REGULAR, epx, ex, row_y + (lh - os_font_metrics(OS_FONT_REGULAR, epx).line_height) / 2, em, th->ws_glyph);
    }
    return end_x;
}

static i32 md_draw_fence_row(NoteUi *ui, const NoteTab *tab, const VisRowInfo *vr, Str lstr, Rect text_r,
                             i32 text_pad_x, i32 lh, i32 fpx, f32 dpi, i32 eff_tab_w, b32 hot,
                             const SynSpan *spans, i32 span_count, Str find_q, i64 sel_lo, i64 sel_hi, b32 has_sel) {
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    i32 card_w = 0, card_x = md_fence_card_x(text_r, text_pad_x, &card_w);
    Color card_bg = md_blend_color(th->bg, th->bar_bg, MD_BLEND_CARD_PCT);
    if (vr->md_kind == MD_ROW_FENCE_OPEN) {
        md_draw_card_strip(c, card_x, vr->y, card_w, vr->row_h, md_blend_color(th->bg, th->bar_bg, MD_BLEND_HDR_PCT), th->bar_border, 1, 1);
        (void)ovl_draw_line_tint_rect(app, c, th, vr->line_idx, rect_make(card_x + 1, vr->y + 1, i32_max(0, card_w - 2), i32_max(0, vr->row_h - 2)), dpi, 0, 0);
        i32 lpx = i32_max(UI_FONT_PX_MIN, fpx - ui_sc(dpi, (f32)MD_PAD_XS, 1));
        Str lbl = (vr->md_fence_lang != SYN_LANG_PLAIN) ? syn_lang_label((SynLang)vr->md_fence_lang) : STR("Code");
        draw_text(c, OS_FONT_BOLD, lpx, card_x + ui_sc(dpi, (f32)MD_CODE_PAD_X, MD_CODE_PAD_MIN),
                  vr->y + (vr->row_h - os_font_metrics(OS_FONT_BOLD, lpx).line_height) / 2, lbl, th->muted_text);
        Rect cr = md_fence_copy_rect(text_r, text_pad_x, vr->y, vr->row_h, fpx, dpi);
        b32 chot = hot && ui_region_contains(cr, ui->f.inp->mouse_x, ui->f.inp->mouse_y);
        draw_rect_fill(c, cr, chot ? th->hover_bg : md_blend_color(th->bar_bg, th->active_bg, MD_BLEND_PILL_PCT));
        draw_rect_outline(c, cr, chot ? th->accent_bg : th->bar_border, 1);
        Str ctxt = STR("Copy");
        draw_text(c, OS_FONT_REGULAR, lpx, cr.x + (cr.w - os_text_width(OS_FONT_REGULAR, lpx, ctxt)) / 2,
                  cr.y + (cr.h - os_font_metrics(OS_FONT_REGULAR, lpx).line_height) / 2, ctxt, chot ? th->text : th->muted_text);
        return card_x + card_w;
    }
    if (vr->md_kind == MD_ROW_FENCE_CLOSE) {
        i32 sh = i32_clamp(MD_PAD_MD, vr->row_h / 2, i32_max(MD_PAD_MD, vr->row_h - MD_PAD_SM));
        md_draw_card_strip(c, card_x, vr->y, card_w, sh, card_bg, th->bar_border, 0, 1);
        (void)ovl_draw_line_tint_rect(app, c, th, vr->line_idx, rect_make(card_x + 1, vr->y, i32_max(0, card_w - 2), i32_max(0, sh - 1)), dpi, 0, 0);
        return card_x + card_w;
    }
    md_draw_card_strip(c, card_x, vr->y, card_w, vr->row_h, card_bg, th->bar_border, 0, 0);
    i32 code_x = card_x + ui_sc(dpi, (f32)MD_CODE_PAD_X, MD_CODE_PAD_MIN) - (app->word_wrap ? 0 : tab->scroll_x);
    i32 body_y = vr->y + vr->md_pad_top;
    Rect clip_r = rect_make(card_x + 1, vr->y, i32_max(0, card_w - 2), vr->row_h);
    canvas_push_clip(c, clip_r);
    b32 row_hl = editor_draw_row_overlay_bg_style(app, c, th, lstr, vr->line_idx, vr->seg_start, vr->seg_end,
                                                  body_y, lh, clip_r, code_x, OS_FONT_CODE, fpx, dpi, eff_tab_w);
    if (find_q.len > 0 && md_hl_find_on_styled_row(c, th, lstr, vr->seg_start, vr->seg_end, vr->line_doc_start,
                                                   find_q, app->find_case_sensitive, app->find_whole_word,
                                                   sel_lo, sel_hi, has_sel, code_x, body_y, lh, OS_FONT_CODE, fpx, eff_tab_w)) {
        row_hl = 1;
    }
    const SynSpan *use_sp = (vr->syn_base_off >= 0) ? spans : 0;
    i32 use_n = (vr->syn_base_off >= 0) ? span_count : 0, use_b = (vr->syn_base_off >= 0) ? vr->syn_base_off : 0;
    if (app->syntax_highlight && vr->md_level == 1u && vr->md_fence_lang != SYN_LANG_PLAIN && lstr.len > 0) {
        b32 cov = 0;
        for (i32 i = 0; use_sp && i < use_n && use_sp[i].start < use_b + (i32)lstr.len; ++i) {
            if (use_sp[i].end > use_b) cov = 1;
        }
        if (!cov) {
            SynSpan *ls = arena_push_raw(&app->frame, SynSpan, MD_LINE_SPAN_CAP);
            use_n = syn_tokenize(lstr, (SynLang)vr->md_fence_lang, ls, MD_LINE_SPAN_CAP);
            use_sp = ls;
            use_b = 0;
        }
    }
    i32 end_x = md_draw_code_text_row(c, th, lstr, vr->seg_start, vr->seg_end, code_x, body_y, lh, fpx, dpi, eff_tab_w,
                                      app->show_whitespace, use_sp, use_n, use_b, vr->is_last_subrow, tab->doc.eol, !row_hl, color_pack_xrgb(card_bg));
    canvas_pop_clip(c);
    return end_x;
}

static i32 md_draw_row(NoteUi *ui, const NoteTab *tab, const VisRowInfo *vr, Str lstr, Rect text_r,
                       i32 base_x, i32 text_pad_x, i32 lh, i32 fpx, f32 dpi, i32 eff_tab_w, b32 hot,
                       const SynSpan *spans, i32 span_count, Str find_q, i64 sel_lo, i64 sel_hi, b32 has_sel, u32 bg_norm_px) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    if (vr->md_kind == MD_ROW_FENCE_OPEN || vr->md_kind == MD_ROW_FENCE_BODY || vr->md_kind == MD_ROW_FENCE_CLOSE) {
        return md_draw_fence_row(ui, tab, vr, lstr, text_r, text_pad_x, lh, fpx, dpi, eff_tab_w, hot, spans, span_count, find_q, sel_lo, sel_hi, has_sel);
    }
    i32 card_w = 0, card_x = md_fence_card_x(text_r, text_pad_x, &card_w);
    if (vr->md_kind == MD_ROW_IMAGE) {
        b32 img_sel = has_sel && sel_lo <= vr->line_doc_start + (i64)lstr.len && sel_hi > vr->line_doc_start;
        md_draw_image_row(ui, tab, vr, lstr, text_r, card_x, card_w, fpx, dpi,
                          md_blend_color(th->bg, th->bar_bg, MD_BLEND_CARD_PCT), img_sel);
        return card_x + card_w;
    }
    if (vr->md_kind == MD_ROW_TABLE_HDR || vr->md_kind == MD_ROW_TABLE_SEP || vr->md_kind == MD_ROW_TABLE_ROW) {
        return md_tbl_draw_row(ui, tab, vr, lstr, text_r, card_x, card_w, fpx, dpi, hot, find_q, sel_lo, sel_hi, has_sel);
    }
    if (vr->md_kind == MD_ROW_HR) {
        (void)ovl_draw_line_tint_rect(ui->app, c, th, vr->line_idx, rect_make(text_r.x, vr->y, text_r.w, vr->row_h), dpi, 0, 0);
        i32 thk = i32_max(1, (i32)(dpi + NE_STROKE_BIAS));
        draw_rect_fill(c, rect_make(card_x, vr->y + (vr->row_h - thk) / 2, card_w, thk), th->bar_border);
        return card_x + card_w;
    }
    Str seg = str_slice(lstr, vr->seg_start, vr->seg_end);
    i32 content_y = vr->y + vr->md_pad_top, content_h = i32_max(1, vr->row_h - vr->md_pad_top - vr->md_pad_bot);
    i32 tx = base_x, use_px = fpx;
    OS_FontStyle st = OS_FONT_REGULAR;
    md_row_inline_layout(vr, lstr, text_r, base_x, text_pad_x, ui->app->word_wrap ? 0 : tab->scroll_x, fpx, dpi, &tx, &st, &use_px);
    Color col = th->text;
    TextDeco deco = DECO_NONE;
    u32 row_bg_px = bg_norm_px;
    i32 rule_extra = (vr->md_kind == MD_ROW_HEADING && vr->md_level <= MD_H_RULE_LEVEL) ? ui_sc(dpi, (f32)MD_PAD_SM, MD_PAD_XS) : 0;
    i32 hl_h = i32_max(1, content_h - rule_extra);
    if (vr->md_kind == MD_ROW_QUOTE) {
        Color q_bg = md_blend_color(th->bg, th->bar_bg, MD_BLEND_QUOTE_PCT);
        draw_rect_fill(c, rect_make(card_x, vr->y, card_w, vr->row_h), q_bg);
        col = md_blend_color(th->text, th->muted_text, MD_BLEND_QUOTE_TXT_PCT);
        row_bg_px = color_pack_xrgb(q_bg);
    }
    MdHlRect *hls = arena_push_raw(&ui->app->frame, MdHlRect, MD_HL_MAX_RECTS);
    i32 hl_n = 0;
    b32 had_hl = md_hl_inline_row_highlights(ui->app, c, th, vr, lstr, seg, text_r, base_x, card_x, tx,
                                             content_y, content_h, hl_h, st, use_px, dpi, eff_tab_w,
                                             find_q, sel_lo, sel_hi, has_sel, hls, &hl_n);
    if (vr->md_kind == MD_ROW_QUOTE) {
        i32 bw = ui_sc(dpi, (f32)MD_QUOTE_BAR_W, MD_PAD_XS), bg = ui_sc(dpi, (f32)MD_PAD_SM, MD_PAD_XS);
        for (i32 k = 0; k < i32_clamp(1, (i32)vr->md_level, MD_QUOTE_MAX_DEPTH); ++k) {
            draw_rect_fill(c, rect_make(card_x + k * (bw + bg), vr->y, bw, vr->row_h), th->accent_bg);
        }
    } else if (vr->md_kind == MD_ROW_LIST && vr->subrow == 0) {
        i32 ind = (i32)vr->md_level * ui_sc(dpi, (f32)MD_LIST_INDENT_UNIT, MD_LIST_INDENT_MIN);
        Str ord = md_ordered_marker_slice(lstr);
        Color bul_col = md_blend_color(th->text, th->muted_text, MD_BLEND_BULLET_PCT);
        if (ord.len > 0) {
            draw_text(c, OS_FONT_BOLD, fpx, base_x + ind, content_y + (content_h - os_font_metrics(OS_FONT_BOLD, fpx).line_height) / 2, ord, bul_col);
        } else {
            md_hl_draw_bullet(c, base_x, ind, content_y, content_h, vr->md_level, fpx, dpi, bul_col);
        }
    } else if (vr->md_kind == MD_ROW_TASK_UNCHECKED || vr->md_kind == MD_ROW_TASK_CHECKED) {
        b32 chk = (vr->md_kind == MD_ROW_TASK_CHECKED);
        if (vr->subrow == 0) {
            Rect box_r = md_task_checkbox_rect(base_x, content_y, content_h, vr->md_level, fpx, dpi);
            Rect hit_r = rect_make(box_r.x - MD_PAD_XS, box_r.y - MD_PAD_XS, box_r.w + MD_PAD_XS * 2, box_r.h + MD_PAD_XS * 2);
            b32 bhot = hot && ui_region_contains(hit_r, ui->f.inp->mouse_x, ui->f.inp->mouse_y);
            draw_rect_fill(c, box_r, chk ? th->accent_bg : (bhot ? th->hover_bg : th->input_bg));
            draw_rect_outline(c, box_r, (chk || bhot) ? th->accent_bg : th->input_border, 1);
            if (chk) draw_icon_aa(c, rect_pad(box_r, ui_sc(dpi, (f32)MD_PAD_XS, MD_PAD_XS)), DRAW_ICON_CHECK, th->accent_fg);
        }
        if (chk) {
            col = th->muted_text;
            deco = DECO_STRIKETHROUGH;
        }
    }
    MdLinkHit draw_hl = {0};
    draw_hl.hls = hls;
    draw_hl.hl_count = hl_n;
    i32 ty = content_y + (hl_h - os_font_metrics(st, use_px).line_height) / 2;
    i32 end_x = md_draw_inline_runs(c, th, seg, tx, ty, content_y, hl_h, st, use_px, dpi, eff_tab_w, col, deco, !had_hl, row_bg_px, 0, hl_n > 0 ? &draw_hl : 0);
    if (vr->md_kind == MD_ROW_HEADING && vr->md_level <= MD_H_RULE_LEVEL && vr->is_last_subrow) {
        draw_rect_fill(c, rect_make(card_x, vr->y + vr->row_h - 1, card_w, 1), th->bar_border);
    }
    return end_x;
}

#include "app/note_md_edit.h"
