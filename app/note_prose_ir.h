#pragma once

/*
 * app/note_prose_ir.h — Shared Zero-Alloc Rich Markdown Pull Iterator (Pure C11).
 *
 * Single source of truth for block-level and inline-level Rich Markdown parsing,
 * shared by PDF, RTF, HTML, and Wave 6 DOCX/ODT writers.
 * Zero heap allocations, zero recursion, zero libc/POSIX headers, Win64 stack safe.
 */

#include "app/note_doc.h"

typedef u8 NoteProseBlockKind;
enum {
    PROSE_BLANK      = 0,
    PROSE_HEADING    = 1,
    PROSE_PARA       = 2,
    PROSE_LIST_ITEM  = 3,
    PROSE_QUOTE      = 4,
    PROSE_CODE_FENCE = 5,
    PROSE_TABLE      = 6,
    PROSE_IMAGE      = 7,
    PROSE_HR         = 8,
    PROSE_PAGEBREAK  = 9,
};

typedef u8 NoteProseAlign;
enum {
    PROSE_ALIGN_LEFT    = 0,
    PROSE_ALIGN_CENTER  = 1,
    PROSE_ALIGN_RIGHT   = 2,
    PROSE_ALIGN_JUSTIFY = 3,
};

typedef u8 NoteProseRunKind;
enum {
    RUN_TEXT        = 0,
    RUN_BOLD        = 1,
    RUN_ITALIC      = 2,
    RUN_BOLD_ITALIC = 3,
    RUN_UNDER       = 4,
    RUN_STRIKE      = 5,
    RUN_HIGHLIGHT   = 6,
    RUN_CODE        = 7,
    RUN_LINK        = 8,
    RUN_IMAGE       = 9,
};

enum {
    PROSE_ST_BOLD      = 1u << 0,
    PROSE_ST_ITALIC    = 1u << 1,
    PROSE_ST_UNDER     = 1u << 2,
    PROSE_ST_STRIKE    = 1u << 3,
    PROSE_ST_HIGHLIGHT = 1u << 4,
    PROSE_ST_CODE      = 1u << 5,
    PROSE_ST_LINK      = 1u << 6,
};

enum {
    PROSE_MAX_HEAD_LVL    = 6,
    PROSE_TBL_MAX_COLS    = 16,
    PROSE_TBL_MAX_ROWS    = 256,
    PROSE_HR_MIN_MARKS    = 3,
    PROSE_FENCE_MIN       = 3,
    PROSE_U_TAG_LEN       = 3,
    PROSE_U_CLOSE_LEN     = 4,
    PROSE_CHK_PREFIX      = 4,
    PROSE_IMG_MIN_LEN     = 5,
    PROSE_INLINE_MAX_NEST = 8,
    PROSE_TAB_SPACES      = 4,
};

typedef struct {
    NoteProseBlockKind kind;
    NoteProseAlign     align;
    i32                heading_level;
    b32                list_ordered;
    b32                is_checkbox;
    b32                checked;
    i32                list_indent;
    i32                tbl_cols;
    NoteProseAlign     tbl_aligns[PROSE_TBL_MAX_COLS];
    i64                start_line;
    i64                tbl_body_start;
    i64                end_line;
    Str                text;
    Str                list_marker;
    Str                fence_lang;
    Str                img_alt;
    Str                img_src;
} NoteProseBlock;

typedef struct {
    const NoteDoc *doc;
    i64            total_lines;
    i64            line_idx;
    u8            *lbuf;
    isize          lbuf_cap;
    u8            *nbuf;
    isize          nbuf_cap;
    NoteProseAlign pending_align;
} NoteProseIter;

typedef struct {
    NoteProseRunKind kind;
    u32              flags;
    Str              text;
    Str              url;
} NoteProseRun;

typedef struct {
    isize end_pos;
    isize close_len;
    u32   prev_flags;
    Str   prev_url;
} NoteProseInlineFrame;

typedef struct {
    Str                  src;
    isize                pos;
    u32                  flags;
    Str                  cur_url;
    NoteProseInlineFrame stack[PROSE_INLINE_MAX_NEST];
    i32                  depth;
} NoteProseInlineIter;

/* ---- Block Classification Helpers ---- */

static isize prose_find_delim(Str s, isize from, isize limit, Str d) {
    for (isize i = from; i + d.len <= limit; ++i) {
        if (mem_eq(s.data + i, d.data, (usize)d.len)) return i;
    }
    return IDX_NONE;
}

static b32 prose_is_pagebreak(Str line) {
    Str t = str_trim(line);
    return str_eq_nocase(t, STR("<!-- pagebreak -->")) ||
           str_eq_nocase(t, STR("<!-- page-break -->"));
}

static b32 prose_parse_align(Str line, NoteProseAlign *out_al, Str *out_rest) {
    Str t = str_trim(line);
    if (!str_starts_with_nocase(t, STR("<!-- align:"))) return 0;
    isize cl = str_find(t, STR("-->"));
    if (cl < 0) return 0;
    Str k = str_trim(str_slice(t, (isize)sizeof("<!-- align:") - 1, cl));
    NoteProseAlign al = PROSE_ALIGN_LEFT;
    if (str_eq_nocase(k, STR("center"))) al = PROSE_ALIGN_CENTER;
    else if (str_eq_nocase(k, STR("right"))) al = PROSE_ALIGN_RIGHT;
    else if (str_eq_nocase(k, STR("justify"))) al = PROSE_ALIGN_JUSTIFY;
    else if (str_eq_nocase(k, STR("left"))) al = PROSE_ALIGN_LEFT;
    else return 0;
    if (out_al) *out_al = al;
    if (out_rest) *out_rest = str_trim(str_slice(t, cl + PROSE_HR_MIN_MARKS, t.len));
    return 1;
}

static b32 prose_is_hr(Str line) {
    Str t = str_trim(line);
    if (t.len < PROSE_HR_MIN_MARKS) return 0;
    u8 ch = t.data[0];
    if (ch != '-' && ch != '*' && ch != '_') return 0;
    i32 cnt = 0;
    for (isize i = 0; i < t.len; ++i) {
        if (t.data[i] == ch) cnt++;
        else if (t.data[i] != ' ' && t.data[i] != '\t') return 0;
    }
    return cnt >= PROSE_HR_MIN_MARKS;
}

static b32 prose_is_fence(Str line, u8 *out_ch, Str *out_lang) {
    Str t = str_trim(line);
    if (t.len < PROSE_FENCE_MIN) return 0;
    u8 c = t.data[0];
    if ((c == '`' || c == '~') && t.data[1] == c && t.data[2] == c) {
        if (out_ch) *out_ch = c;
        if (out_lang) {
            isize p = PROSE_FENCE_MIN;
            while (p < t.len && t.data[p] == c) p++;
            *out_lang = str_trim(str_slice(t, p, t.len));
        }
        return 1;
    }
    return 0;
}

static i32 prose_heading_level(Str line, Str *out_text) {
    isize i = 0;
    while (i < line.len && line.data[i] == '#' && i < PROSE_MAX_HEAD_LVL) i++;
    if (i > 0 && i < line.len && line.data[i] == ' ') {
        if (out_text) *out_text = str_trim(str_slice(line, i + 1, line.len));
        return (i32)i;
    }
    return 0;
}

static b32 prose_is_checkbox(Str body, b32 *out_checked, Str *out_text) {
    if (body.len >= PROSE_CHK_PREFIX && body.data[0] == '[' &&
        body.data[2] == ']' && body.data[PROSE_HR_MIN_MARKS] == ' ' &&
        (body.data[1] == ' ' || body.data[1] == 'x' || body.data[1] == 'X')) {
        if (out_checked) *out_checked = (body.data[1] != ' ');
        if (out_text) *out_text = str_slice(body, PROSE_CHK_PREFIX, body.len);
        return 1;
    }
    return 0;
}

static b32 prose_is_num_list(Str trimmed, isize *out_dot_pos) {
    isize dp = 0;
    while (dp < trimmed.len && ascii_is_digit(trimmed.data[dp]) && dp < PROSE_MAX_HEAD_LVL) dp++;
    if (dp > 0 && dp + 1 < trimmed.len && trimmed.data[dp] == '.' && trimmed.data[dp + 1] == ' ') {
        if (out_dot_pos) *out_dot_pos = dp;
        return 1;
    }
    return 0;
}

static i32 prose_split_tbl(Str line, Str cells[PROSE_TBL_MAX_COLS]) {
    Str t = str_trim(line);
    if (t.len == 0 || str_find(t, STR("|")) < 0) return 0;
    isize s = (t.data[0] == '|') ? 1 : 0;
    isize e = (t.len > s && t.data[t.len - 1] == '|') ? t.len - 1 : t.len;
    i32 cols = 0;
    for (isize i = s; i <= e && cols < PROSE_TBL_MAX_COLS; ) {
        isize nxt = i;
        while (nxt < e && t.data[nxt] != '|') {
            if (t.data[nxt] == '\\' && nxt + 1 < e) {
                nxt += 2;
                continue;
            }
            nxt++;
        }
        cells[cols++] = str_trim(str_slice(t, i, nxt));
        if (nxt >= e) break;
        i = nxt + 1;
    }
    return cols;
}

static b32 prose_is_tbl_sep(Str line, i32 *out_cols, NoteProseAlign aligns[PROSE_TBL_MAX_COLS]) {
    Str cells[PROSE_TBL_MAX_COLS];
    i32 cols = prose_split_tbl(line, cells);
    if (cols <= 0) return 0;
    for (i32 c = 0; c < cols; ++c) {
        Str cell = cells[c];
        if (cell.len == 0) return 0;
        b32 lc = (cell.data[0] == ':');
        b32 rc = (cell.data[cell.len - 1] == ':');
        i32 ds = 0;
        for (isize k = lc ? 1 : 0; k < (rc ? cell.len - 1 : cell.len); ++k) {
            if (cell.data[k] != '-') return 0;
            ds++;
        }
        if (ds < 1) return 0;
        aligns[c] = (lc && rc) ? PROSE_ALIGN_CENTER
                               : (rc ? PROSE_ALIGN_RIGHT : PROSE_ALIGN_LEFT);
    }
    if (out_cols) *out_cols = cols;
    return 1;
}

static b32 prose_parse_image_line(Str trimmed, Str *out_alt, Str *out_src) {
    if (trimmed.len < PROSE_IMG_MIN_LEN || trimmed.data[0] != '!' ||
        trimmed.data[1] != '[' || trimmed.data[trimmed.len - 1] != ')') {
        return 0;
    }
    isize rb = prose_find_delim(trimmed, 2, trimmed.len, STR("]("));
    if (rb == IDX_NONE || rb + 2 >= trimmed.len - 1) return 0;
    Str inner = str_trim(str_slice(trimmed, rb + 2, trimmed.len - 1));
    if (inner.len <= 0) return 0;
    Str src = inner;
    if (inner.data[0] == '<') {
        isize gt = prose_find_delim(inner, 1, inner.len, STR(">"));
        if (gt <= 1) return 0;
        src = str_slice(inner, 1, gt);
    } else {
        isize sp = 0;
        while (sp < inner.len && inner.data[sp] != ' ' && inner.data[sp] != '\t') sp++;
        if (sp <= 0) return 0;
        src = str_slice(inner, 0, sp);
    }
    if (out_alt) *out_alt = str_slice(trimmed, 2, rb);
    if (out_src) *out_src = src;
    return 1;
}

static i32 prose_count_indent(Str line) {
    i32 ind = 0;
    for (isize i = 0; i < line.len; ++i) {
        if (line.data[i] == ' ') ind++;
        else if (line.data[i] == '\t') ind += PROSE_TAB_SPACES;
        else break;
    }
    return ind;
}

/* ---- Block Pull Iterator ---- */

static void note_prose_iter_init(NoteProseIter *it, const NoteDoc *doc,
                                 u8 *lbuf, isize lbuf_cap, u8 *nbuf, isize nbuf_cap) {
    if (!it) return;
    mem_zero(it, sizeof(*it));
    it->doc = doc;
    it->total_lines = doc ? doc_total_lines(doc) : 0;
    it->lbuf = lbuf;
    it->lbuf_cap = lbuf_cap;
    it->nbuf = nbuf;
    it->nbuf_cap = nbuf_cap;
    it->pending_align = PROSE_ALIGN_LEFT;
}

static void note_prose_iter_begin(NoteProseIter *it, Arena *scratch, const NoteDoc *doc) {
    u8 *lbuf = scratch ? arena_push_raw(scratch, u8, NOTE_LINE_READ_CAP) : 0;
    u8 *nbuf = scratch ? arena_push_raw(scratch, u8, NOTE_LINE_READ_CAP) : 0;
    note_prose_iter_init(it, doc, lbuf, NOTE_LINE_READ_CAP, nbuf, NOTE_LINE_READ_CAP);
}

static Str note_prose_read_line(const NoteProseIter *it, i64 line_idx) {
    if (!it || !it->doc || !it->nbuf || it->nbuf_cap <= 0 ||
        line_idx < 0 || line_idx >= it->total_lines) {
        return STR_EMPTY;
    }
    i64 len = doc_read_line(it->doc, line_idx, it->nbuf, (i64)it->nbuf_cap, 0, 0);
    return str_make(it->nbuf, (isize)len);
}

static i32 note_prose_tbl_row(const NoteProseIter *it, i64 line_idx, Str cells[PROSE_TBL_MAX_COLS]) {
    Str row = note_prose_read_line(it, line_idx);
    return prose_split_tbl(row, cells);
}

static b32 note_prose_iter_next(NoteProseIter *it, NoteProseBlock *out) {
    if (!it || !out || !it->doc || !it->lbuf || it->lbuf_cap <= 0) return 0;
    while (it->line_idx < it->total_lines) {
        i64 ln = it->line_idx++;
        i64 llen = doc_read_line(it->doc, ln, it->lbuf, (i64)it->lbuf_cap, 0, 0);
        Str line = str_make(it->lbuf, (isize)llen);

        mem_zero(out, sizeof(*out));
        out->start_line = ln;
        out->end_line = ln + 1;

        if (prose_is_pagebreak(line)) {
            out->kind = PROSE_PAGEBREAK;
            it->pending_align = PROSE_ALIGN_LEFT;
            return 1;
        }
        Str after_al = STR_EMPTY;
        NoteProseAlign parsed_al = PROSE_ALIGN_LEFT;
        if (prose_parse_align(line, &parsed_al, &after_al)) {
            it->pending_align = parsed_al;
            if (after_al.len == 0) continue;
            line = after_al;
        }
        Str trimmed = str_trim(line);
        if (trimmed.len == 0) {
            out->kind = PROSE_BLANK;
            return 1;
        }

        out->align = it->pending_align;
        it->pending_align = PROSE_ALIGN_LEFT;

        u8 fence_ch = 0;
        Str flang = STR_EMPTY;
        if (prose_is_fence(line, &fence_ch, &flang)) {
            i64 cl = it->line_idx;
            while (cl < it->total_lines) {
                Str s = note_prose_read_line(it, cl);
                u8 cch = 0;
                if (prose_is_fence(s, &cch, 0) && cch == fence_ch) break;
                cl++;
            }
            out->kind = PROSE_CODE_FENCE;
            out->fence_lang = flang;
            out->start_line = ln + 1;
            out->end_line = cl;
            it->line_idx = (cl < it->total_lines) ? (cl + 1) : it->total_lines;
            return 1;
        }
        if (prose_is_hr(line)) {
            out->kind = PROSE_HR;
            return 1;
        }

        Str htxt = STR_EMPTY;
        i32 hlvl = prose_heading_level(line, &htxt);
        if (hlvl > 0) {
            out->kind = PROSE_HEADING;
            out->heading_level = hlvl;
            out->text = htxt;
            return 1;
        }

        if (it->line_idx < it->total_lines && str_find(line, STR("|")) >= 0) {
            Str sep_line = note_prose_read_line(it, it->line_idx);
            i32 ncols = 0;
            if (prose_is_tbl_sep(sep_line, &ncols, out->tbl_aligns)) {
                i64 body_s = ln + 2;
                i64 r = body_s;
                Str tmp_cells[PROSE_TBL_MAX_COLS];
                for (i32 cnt = 0; r < it->total_lines && cnt < PROSE_TBL_MAX_ROWS; ++cnt, ++r) {
                    if (prose_split_tbl(note_prose_read_line(it, r), tmp_cells) == 0) break;
                }
                out->kind = PROSE_TABLE;
                out->tbl_cols = ncols;
                out->start_line = ln;
                out->tbl_body_start = body_s;
                out->end_line = r;
                it->line_idx = r;
                return 1;
            }
        }

        Str img_alt = STR_EMPTY;
        Str img_src = STR_EMPTY;
        if (prose_parse_image_line(trimmed, &img_alt, &img_src)) {
            out->kind = PROSE_IMAGE;
            out->img_alt = img_alt;
            out->img_src = img_src;
            out->text = line;
            return 1;
        }

        if (trimmed.data[0] == '>') {
            Str qt = str_slice(trimmed, 1, trimmed.len);
            if (qt.len > 0 && qt.data[0] == ' ') qt = str_slice(qt, 1, qt.len);
            out->kind = PROSE_QUOTE;
            out->text = qt;
            return 1;
        }

        if ((trimmed.data[0] == '-' || trimmed.data[0] == '*' || trimmed.data[0] == '+') &&
            trimmed.len >= 2 && trimmed.data[1] == ' ') {
            Str body = str_slice(trimmed, 2, trimmed.len);
            b32 checked = 0;
            Str chk_txt = STR_EMPTY;
            out->kind = PROSE_LIST_ITEM;
            out->list_ordered = 0;
            out->list_indent = prose_count_indent(line);
            out->list_marker = str_slice(trimmed, 0, 1);
            if (prose_is_checkbox(body, &checked, &chk_txt)) {
                out->is_checkbox = 1;
                out->checked = checked;
                out->text = chk_txt;
            } else {
                out->text = body;
            }
            return 1;
        }

        isize dp = 0;
        if (prose_is_num_list(trimmed, &dp)) {
            out->kind = PROSE_LIST_ITEM;
            out->list_ordered = 1;
            out->list_indent = prose_count_indent(line);
            out->list_marker = str_slice(trimmed, 0, dp + 1);
            out->text = str_slice(trimmed, dp + 2, trimmed.len);
            return 1;
        }

        out->kind = PROSE_PARA;
        out->text = line;
        return 1;
    }
    return 0;
}

/* ---- Zero-Alloc Non-Recursive Inline Run Pull Iterator ---- */

static NoteProseRunKind prose_run_kind_from_flags(u32 flags) {
    if (flags & PROSE_ST_CODE) return RUN_CODE;
    if (flags & PROSE_ST_LINK) return RUN_LINK;
    if ((flags & (PROSE_ST_BOLD | PROSE_ST_ITALIC)) == (PROSE_ST_BOLD | PROSE_ST_ITALIC)) {
        return RUN_BOLD_ITALIC;
    }
    if (flags & PROSE_ST_BOLD) return RUN_BOLD;
    if (flags & PROSE_ST_ITALIC) return RUN_ITALIC;
    if (flags & PROSE_ST_UNDER) return RUN_UNDER;
    if (flags & PROSE_ST_STRIKE) return RUN_STRIKE;
    if (flags & PROSE_ST_HIGHLIGHT) return RUN_HIGHLIGHT;
    return RUN_TEXT;
}

static void note_prose_inline_init(NoteProseInlineIter *it, Str line) {
    if (!it) return;
    mem_zero(it, sizeof(*it));
    it->src = line;
}

static b32 prose_inline_match_delim(Str s, isize pos, isize limit,
                                    isize *out_open_len, isize *out_close_pos,
                                    isize *out_close_len, u32 *out_add_flags,
                                    Str *out_url, b32 *out_is_code, b32 *out_is_img) {
    u8 c = s.data[pos];
    *out_is_code = 0;
    *out_is_img = 0;
    *out_url = STR_EMPTY;
    if (c == '`') {
        isize cl = prose_find_delim(s, pos + 1, limit, STR("`"));
        if (cl > pos) {
            *out_open_len = 1;
            *out_close_pos = cl;
            *out_close_len = 1;
            *out_add_flags = PROSE_ST_CODE;
            *out_is_code = 1;
            return 1;
        }
    } else if (c == '<' && str_starts_with_nocase(str_slice(s, pos, limit), STR("<u>"))) {
        isize cl = str_find_nocase_from(str_slice(s, 0, limit), STR("</u>"), pos + PROSE_U_TAG_LEN);
        if (cl > pos) {
            *out_open_len = PROSE_U_TAG_LEN;
            *out_close_pos = cl;
            *out_close_len = PROSE_U_CLOSE_LEN;
            *out_add_flags = PROSE_ST_UNDER;
            return 1;
        }
    } else if ((c == '*' || c == '_') && pos + 2 < limit &&
               s.data[pos + 1] == c && s.data[pos + 2] == c) {
        Str d = str_slice(s, pos, pos + PROSE_HR_MIN_MARKS);
        isize cl = prose_find_delim(s, pos + PROSE_HR_MIN_MARKS, limit, d);
        if (cl > pos + PROSE_HR_MIN_MARKS) {
            *out_open_len = PROSE_HR_MIN_MARKS;
            *out_close_pos = cl;
            *out_close_len = PROSE_HR_MIN_MARKS;
            *out_add_flags = PROSE_ST_BOLD | PROSE_ST_ITALIC;
            return 1;
        }
    } else if ((c == '*' || c == '_' || c == '~' || c == '=') &&
               pos + 1 < limit && s.data[pos + 1] == c) {
        Str d = str_slice(s, pos, pos + 2);
        isize cl = prose_find_delim(s, pos + 2, limit, d);
        if (cl > pos + 2) {
            *out_open_len = 2;
            *out_close_pos = cl;
            *out_close_len = 2;
            *out_add_flags = (c == '~') ? PROSE_ST_STRIKE
                                        : ((c == '=') ? PROSE_ST_HIGHLIGHT : PROSE_ST_BOLD);
            return 1;
        }
    } else if ((c == '*' || c == '_') && pos + 1 < limit && s.data[pos + 1] != ' ') {
        isize cl = prose_find_delim(s, pos + 1, limit, str_slice(s, pos, pos + 1));
        if (cl > pos + 1) {
            *out_open_len = 1;
            *out_close_pos = cl;
            *out_close_len = 1;
            *out_add_flags = PROSE_ST_ITALIC;
            return 1;
        }
    } else if (c == '!' && pos + 1 < limit && s.data[pos + 1] == '[') {
        isize rb = prose_find_delim(s, pos + 2, limit, STR("]("));
        isize rp = (rb > pos + 1) ? prose_find_delim(s, rb + 2, limit, STR(")")) : IDX_NONE;
        if (rp > rb + 1) {
            *out_open_len = 2;
            *out_close_pos = rb;
            *out_close_len = (rp + 1) - rb;
            *out_add_flags = 0;
            *out_url = str_trim(str_slice(s, rb + 2, rp));
            *out_is_img = 1;
            return 1;
        }
    } else if (c == '[') {
        isize rb = prose_find_delim(s, pos + 1, limit, STR("]("));
        isize rp = (rb > pos) ? prose_find_delim(s, rb + 2, limit, STR(")")) : IDX_NONE;
        if (rp > rb + 1) {
            *out_open_len = 1;
            *out_close_pos = rb;
            *out_close_len = (rp + 1) - rb;
            *out_add_flags = PROSE_ST_LINK;
            *out_url = str_trim(str_slice(s, rb + 2, rp));
            return 1;
        }
    }
    return 0;
}

static b32 note_prose_inline_next(NoteProseInlineIter *it, NoteProseRun *out) {
    if (!it || !out) return 0;
    Str s = it->src;
    for (;;) {
        while (it->depth > 0 && it->pos >= it->stack[it->depth - 1].end_pos) {
            NoteProseInlineFrame fr = it->stack[--it->depth];
            it->pos = fr.end_pos + fr.close_len;
            it->flags = fr.prev_flags;
            it->cur_url = fr.prev_url;
        }
        isize limit = (it->depth > 0) ? it->stack[it->depth - 1].end_pos : s.len;
        if (it->pos >= limit) {
            if (it->depth > 0) continue;
            return 0;
        }

        isize start = it->pos;
        isize p = start;
        while (p < limit) {
            u8 c = s.data[p];
            if (c == '\\' && p + 1 < limit) {
                if (p > start) break;
                out->kind = prose_run_kind_from_flags(it->flags);
                out->flags = it->flags;
                out->text = str_slice(s, p + 1, p + 2);
                out->url = it->cur_url;
                it->pos = p + 2;
                return 1;
            }
            if (c == '`' || c == '<' || c == '*' || c == '_' ||
                c == '~' || c == '=' || c == '!' || c == '[') {
                isize olen = 0;
                isize cpos = 0;
                isize clen = 0;
                u32 add_fl = 0;
                Str url = STR_EMPTY;
                b32 is_code = 0;
                b32 is_img = 0;
                if (prose_inline_match_delim(s, p, limit, &olen, &cpos, &clen,
                                             &add_fl, &url, &is_code, &is_img)) {
                    if (p > start) break;
                    if (is_img) {
                        out->kind = RUN_IMAGE;
                        out->flags = it->flags;
                        out->text = str_slice(s, p + olen, cpos);
                        out->url = url;
                        it->pos = cpos + clen;
                        return 1;
                    }
                    if (is_code) {
                        out->kind = RUN_CODE;
                        out->flags = it->flags | PROSE_ST_CODE;
                        out->text = str_slice(s, p + olen, cpos);
                        out->url = it->cur_url;
                        it->pos = cpos + clen;
                        return 1;
                    }
                    if (it->depth < PROSE_INLINE_MAX_NEST) {
                        NoteProseInlineFrame *fr = &it->stack[it->depth++];
                        fr->end_pos = cpos;
                        fr->close_len = clen;
                        fr->prev_flags = it->flags;
                        fr->prev_url = it->cur_url;
                        it->flags |= add_fl;
                        if (add_fl & PROSE_ST_LINK) it->cur_url = url;
                        it->pos = p + olen;
                        p = it->pos;
                        start = p;
                        limit = cpos;
                        continue;
                    }
                }
            }
            p++;
        }
        if (p > start) {
            out->kind = prose_run_kind_from_flags(it->flags);
            out->flags = it->flags;
            out->text = str_slice(s, start, p);
            out->url = it->cur_url;
            it->pos = p;
            return 1;
        }
    }
}
