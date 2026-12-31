#ifndef NOTE_EXPORT_PDF_H
#ifndef NOTE_EXPORT_COMMON_READY
#include "app/note_export.h"
#else
#define NOTE_EXPORT_PDF_H

/*
 * app/note_export_pdf.h — Zero-Dependency Pure-C11 PDF 1.4 Exporter (Rich Markdown).
 *
 * Emits spec-compliant PDF 1.4 using the Standard 14 Type1 fonts (Helvetica family + Courier)
 * with WinAnsiEncoding, accurate byte-offset xref table, multi-page flow with running
 * "Page N of M" footers, page breaks, headings, inline styles, lists, checkboxes,
 * blockquotes, fenced code blocks, horizontal rules, and bordered GFM pipe tables.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

enum {
    PDF_ASCII_FIRST     = 32,   PDF_ASCII_LAST      = 126,  PDF_ASCII_TABLE_LEN = 95,
    PDF_WA_SPACE        = 0x20, PDF_WA_DEL          = 0x7F, PDF_WA_NBSP         = 0xA0,
    PDF_WA_LATIN_MAX    = 0xFF, PDF_WA_EURO         = 0x80, PDF_WA_LSQUO_LOW    = 0x82,
    PDF_WA_LDQUO_LOW    = 0x84, PDF_WA_ELLIPSIS     = 0x85, PDF_WA_LSAQUO       = 0x8B,
    PDF_WA_LSQUO        = 0x91, PDF_WA_RSQUO        = 0x92, PDF_WA_LDQUO        = 0x93,
    PDF_WA_RDQUO        = 0x94, PDF_WA_BULLET       = 0x95, PDF_WA_ENDASH       = 0x96,
    PDF_WA_EMDASH       = 0x97, PDF_WA_TM           = 0x99, PDF_WA_RSAQUO       = 0x9B,
    PDF_OCT_SHIFT_HI    = 6,    PDF_OCT_SHIFT_MID   = 3,    PDF_OCT_MASK        = 7,
    PDF_CATALOG_OBJ     = 1,    PDF_PAGES_OBJ       = 2,    PDF_FONT_BASE_OBJ   = 3,
    PDF_FONT_OBJ_COUNT  = 5,    PDF_PAGE_FIRST_OBJ  = 8,    PDF_INIT_PAGES_CAP  = 8,
    PDF_NUM_PREFIX_CAP  = 24,   PDF_CODE_TAB_SPACES = 4,    PDF_SARR_INIT_CAP   = 256,
};

enum {
    PDF_F_REG = 1, PDF_F_BOLD = 2, PDF_F_ITAL = 3, PDF_F_BITAL = 4, PDF_F_MONO = 5,
};

enum {
    PDF_FL_UNDER     = 1u << 0,
    PDF_FL_STRIKE    = 1u << 1,
    PDF_FL_HIGHLIGHT = 1u << 2,
    PDF_FL_CODE      = 1u << 3,
    PDF_FL_LINK      = 1u << 4,
    PDF_FL_MUTED     = 1u << 5,
};

static const u32 kPdfWaCp[] = {
    0x2013u, 0x2014u, 0x2018u, 0x2019u, 0x201Au, 0x201Cu, 0x201Du,
    0x201Eu, 0x2022u, 0x2026u, 0x2039u, 0x203Au, 0x20ACu, 0x2122u,
};
static const u8 kPdfWaByte[] = {
    PDF_WA_ENDASH, PDF_WA_EMDASH, PDF_WA_LSQUO, PDF_WA_RSQUO, PDF_WA_LSQUO_LOW,
    PDF_WA_LDQUO, PDF_WA_RDQUO, PDF_WA_LDQUO_LOW, PDF_WA_BULLET, PDF_WA_ELLIPSIS,
    PDF_WA_LSAQUO, PDF_WA_RSAQUO, PDF_WA_EURO, PDF_WA_TM,
};

static const f32 PDF_LETTER_W      = 612.0f;
static const f32 PDF_LETTER_H      = 792.0f;
static const f32 PDF_A4_W          = 595.0f;
static const f32 PDF_A4_H          = 842.0f;
static const f32 PDF_PT_PER_IN     = 72.0f;
static const f32 PDF_MARGIN_MIN_PT = 24.0f;
static const f32 PDF_CONTENT_MIN_W = 144.0f;
static const f32 PDF_FOOTER_Y      = 36.0f;
static const f32 PDF_FOOTER_SZ     = 8.5f;
static const f32 PDF_BODY_SZ       = 10.5f;
static const f32 PDF_BODY_LH       = 14.5f;
static const f32 PDF_CODE_SZ       = 9.0f;
static const f32 PDF_CODE_LH       = 12.5f;
static const f32 PDF_PARA_GAP      = 6.0f;
static const f32 PDF_HEAD_TOP_GAP  = 10.0f;
static const f32 PDF_HEAD_BOT_GAP  = 5.0f;
static const f32 PDF_HEAD_LH_MULT  = 1.30f;
static const f32 PDF_RULE_GAP      = 8.0f;
static const f32 PDF_LIST_INDENT   = 18.0f;
static const f32 PDF_LIST_NUM_IND  = 22.0f;
static const f32 PDF_QUOTE_INDENT  = 14.0f;
static const f32 PDF_QUOTE_BAR_OFF = 5.0f;
static const f32 PDF_CODE_PAD_X    = 8.0f;
static const f32 PDF_CODE_PAD_Y    = 5.0f;
static const f32 PDF_TBL_CELL_PAD  = 5.0f;
static const f32 PDF_TBL_ROW_H     = 19.0f;
static const f32 PDF_TBL_FONT_SZ   = 9.5f;
static const f32 PDF_CHK_BOX_SZ    = 7.5f;
static const f32 PDF_CHK_BOX_OFF_X = 4.0f;
static const f32 PDF_CHK_PAD       = 1.5f;
static const f32 PDF_CHK_MID_X     = 0.42f;
static const f32 PDF_CHK_END_PAD   = 1.3f;
static const f32 PDF_UNDER_DY      = 2.0f;
static const f32 PDF_STRIKE_MULT   = 0.32f;
static const f32 PDF_BG_PAD_Y      = 2.5f;
static const f32 PDF_BG_H_MULT     = 1.15f;
static const f32 PDF_BOLD_W_MULT   = 1.04f;
static const f32 PDF_EM_DIV        = 1000.0f;
static const f32 PDF_COURIER_W     = 600.0f;
static const f32 PDF_DEF_CHAR_W    = 556.0f;
static const f32 PDF_EMDASH_W      = 1000.0f;
static const f32 PDF_BULLET_W      = 350.0f;
static const f32 PDF_QUOTE_W       = 333.0f;
static const f32 PDF_SQUOTE_W      = 222.0f;
static const f32 PDF_DOUBLE        = 2.0f;
static const f32 PDF_HEAD_SIZES[NOTE_EXP_MAX_HEAD_LVL] = {
    22.0f, 18.0f, 15.0f, 13.0f, 12.0f, 11.0f,
};

static const u16 kPdfHelvW[PDF_ASCII_TABLE_LEN] = {
    278, 278, 355, 556, 556, 889, 667, 191, 333, 333, 389, 584, 278, 333, 278, 278,
    556, 556, 556, 556, 556, 556, 556, 556, 556, 556, 278, 278, 584, 584, 584, 556,
    1015, 667, 667, 722, 722, 667, 611, 778, 722, 278, 500, 667, 556, 833, 722, 778,
    667, 778, 722, 667, 611, 722, 667, 944, 667, 667, 611, 278, 278, 278, 469, 556,
    333, 556, 556, 500, 556, 556, 278, 556, 556, 222, 222, 500, 222, 833, 556, 556,
    556, 556, 333, 500, 278, 556, 500, 722, 500, 500, 500, 334, 260, 334, 584,
};

typedef struct {
    u8 ch;
    u8 font_id;
    u8 flags;
} PdfStyledCh;

typedef struct {
    PdfStyledCh *items;
    i32          len;
    i32          cap;
    b32          oom;
} PdfStyledArr;

typedef struct {
    NoteExpBuf *pages;
    i32         page_count;
    i32         page_cap;
    f32         page_w;
    f32         page_h;
    f32         margin_l;
    f32         margin_r;
    f32         margin_t;
    f32         margin_b;
    f32         content_w;
    f32         cur_y;
    b32         page_has_content;
    b32         oom;
} PdfWriter;

/* ---- WinAnsi Mapping, Widths & Escaping ---- */

static u8 pdf_cp_to_winansi(u32 cp) {
    if (cp >= (u32)PDF_WA_SPACE && cp <= (u32)PDF_ASCII_LAST) return (u8)cp;
    if (cp >= (u32)PDF_WA_NBSP && cp <= (u32)PDF_WA_LATIN_MAX) return (u8)cp;
    if (cp == '\t') return (u8)PDF_WA_SPACE;
    for (isize k = 0; k < countof(kPdfWaCp); ++k) {
        if (cp == kPdfWaCp[k]) return kPdfWaByte[k];
    }
    return (cp < (u32)PDF_WA_SPACE) ? 0 : (u8)'?';
}

static f32 pdf_wa_char_w(u8 wa, u8 font_id, f32 sz) {
    if (font_id == PDF_F_MONO) return (PDF_COURIER_W * sz) / PDF_EM_DIV;
    f32 em = PDF_DEF_CHAR_W;
    if (wa >= (u8)PDF_ASCII_FIRST && wa <= (u8)PDF_ASCII_LAST) {
        em = (f32)kPdfHelvW[wa - (u8)PDF_ASCII_FIRST];
    } else if (wa == (u8)PDF_WA_EMDASH || wa == (u8)PDF_WA_ELLIPSIS || wa == (u8)PDF_WA_TM) {
        em = PDF_EMDASH_W;
    } else if (wa == (u8)PDF_WA_BULLET) {
        em = PDF_BULLET_W;
    } else if (wa == (u8)PDF_WA_LDQUO || wa == (u8)PDF_WA_RDQUO) {
        em = PDF_QUOTE_W;
    } else if (wa == (u8)PDF_WA_LSQUO || wa == (u8)PDF_WA_RSQUO) {
        em = PDF_SQUOTE_W;
    }
    if (font_id == PDF_F_BOLD || font_id == PDF_F_BITAL) em *= PDF_BOLD_W_MULT;
    return (em * sz) / PDF_EM_DIV;
}

static void pdf_emit_wa_byte(NoteExpBuf *b, u8 ch) {
    if (ch == '(' || ch == ')' || ch == '\\') {
        note_exp_buf_char(b, '\\');
        note_exp_buf_char(b, ch);
    } else if (ch >= (u8)PDF_WA_SPACE && ch < (u8)PDF_WA_DEL) {
        note_exp_buf_char(b, ch);
    } else {
        note_exp_buf_char(b, '\\');
        note_exp_buf_char(b, (u8)('0' + ((ch >> PDF_OCT_SHIFT_HI) & PDF_OCT_MASK)));
        note_exp_buf_char(b, (u8)('0' + ((ch >> PDF_OCT_SHIFT_MID) & PDF_OCT_MASK)));
        note_exp_buf_char(b, (u8)('0' + (ch & PDF_OCT_MASK)));
    }
}

/* ---- Page Lifecycle ---- */

static NoteExpBuf *pdf_cur_page(PdfWriter *w) {
    return (w->page_count > 0) ? &w->pages[w->page_count - 1] : 0;
}

static b32 pdf_new_page(PdfWriter *w) {
    if (w->oom) return 0;
    if (w->page_count >= w->page_cap) {
        i32 ncap = w->page_cap > 0 ? w->page_cap * 2 : PDF_INIT_PAGES_CAP;
        NoteExpBuf *np = (NoteExpBuf *)os_mem_realloc(w->pages, (usize)ncap * sizeof(NoteExpBuf));
        if (!np) {
            w->oom = 1;
            return 0;
        }
        w->pages = np;
        w->page_cap = ncap;
    }
    mem_zero(&w->pages[w->page_count], sizeof(NoteExpBuf));
    w->page_count++;
    w->cur_y = w->page_h - w->margin_t;
    w->page_has_content = 0;
    return 1;
}

static void pdf_ensure_space(PdfWriter *w, f32 need_h) {
    if (w->page_count == 0 || (w->cur_y - need_h < w->margin_b && w->page_has_content)) {
        pdf_new_page(w);
    }
}

/* ---- Inline Markdown Parser to Styled WinAnsi Array ---- */

static void pdf_sarr_push(PdfStyledArr *arr, u8 ch, u8 font_id, u8 flags) {
    if (arr->oom || ch == 0) return;
    if (arr->len >= arr->cap) {
        i32 ncap = arr->cap > 0 ? arr->cap * 2 : PDF_SARR_INIT_CAP;
        PdfStyledCh *p = (PdfStyledCh *)os_mem_realloc(arr->items, (usize)ncap * sizeof(PdfStyledCh));
        if (!p) {
            arr->oom = 1;
            return;
        }
        arr->items = p;
        arr->cap = ncap;
    }
    PdfStyledCh sc = { ch, font_id, flags };
    arr->items[arr->len++] = sc;
}

static void pdf_sarr_push_utf8(PdfStyledArr *arr, Str s, u8 font_id, u8 flags) {
    const u8 *p = s.data;
    const u8 *end = s.data + s.len;
    while (p < end) {
        u8 wa = pdf_cp_to_winansi(utf8_next(&p, end));
        if (wa != 0) pdf_sarr_push(arr, wa, font_id, flags);
    }
}

static u8 pdf_pick_font(b32 bold, b32 ital) {
    if (bold && ital) return PDF_F_BITAL;
    if (bold) return PDF_F_BOLD;
    if (ital) return PDF_F_ITAL;
    return PDF_F_REG;
}

static void pdf_parse_inline(PdfStyledArr *out, Str line, b32 bold, b32 ital, u8 flags) {
    isize i = 0;
    u8 cur_f = pdf_pick_font(bold, ital);
    while (i < line.len) {
        u8 c = line.data[i];
        if (c == '\\' && i + 1 < line.len) {
            u8 wa = pdf_cp_to_winansi((u32)line.data[i + 1]);
            if (wa) pdf_sarr_push(out, wa, cur_f, flags);
            i += 2;
            continue;
        }
        if (c == '`') {
            isize cl = note_exp_find_delim(line, i + 1, STR("`"));
            if (cl > i) {
                pdf_sarr_push_utf8(out, str_slice(line, i + 1, cl),
                                   PDF_F_MONO, (u8)(flags | PDF_FL_CODE));
                i = cl + 1;
                continue;
            }
        }
        if (c == '<' && str_starts_with_nocase(str_slice(line, i, line.len), STR("<u>"))) {
            isize cl = str_find_nocase_from(line, STR("</u>"), i + NOTE_EXP_U_TAG_LEN);
            if (cl > i) {
                pdf_parse_inline(out, str_slice(line, i + NOTE_EXP_U_TAG_LEN, cl),
                                 bold, ital, (u8)(flags | PDF_FL_UNDER));
                i = cl + NOTE_EXP_U_CLOSE_LEN;
                continue;
            }
        }
        if ((c == '*' || c == '_') && i + 2 < line.len &&
            line.data[i + 1] == c && line.data[i + 2] == c) {
            Str d = str_slice(line, i, i + NOTE_EXP_HR_MIN_MARKS);
            isize cl = note_exp_find_delim(line, i + NOTE_EXP_HR_MIN_MARKS, d);
            if (cl > i + NOTE_EXP_HR_MIN_MARKS) {
                pdf_parse_inline(out, str_slice(line, i + NOTE_EXP_HR_MIN_MARKS, cl), 1, 1, flags);
                i = cl + NOTE_EXP_HR_MIN_MARKS;
                continue;
            }
        }
        if ((c == '*' || c == '_' || c == '~' || c == '=') &&
            i + 1 < line.len && line.data[i + 1] == c) {
            Str d = str_slice(line, i, i + 2);
            isize cl = note_exp_find_delim(line, i + 2, d);
            if (cl > i + 2) {
                b32 nb = bold || (c == '*' || c == '_');
                u8 nf = flags;
                if (c == '~') nf |= PDF_FL_STRIKE;
                else if (c == '=') nf |= PDF_FL_HIGHLIGHT;
                pdf_parse_inline(out, str_slice(line, i + 2, cl), nb, ital, nf);
                i = cl + 2;
                continue;
            }
        }
        if ((c == '*' || c == '_') && i + 1 < line.len && line.data[i + 1] != ' ') {
            isize cl = note_exp_find_delim(line, i + 1, str_slice(line, i, i + 1));
            if (cl > i + 1) {
                pdf_parse_inline(out, str_slice(line, i + 1, cl), bold, 1, flags);
                i = cl + 1;
                continue;
            }
        }
        if (c == '!' && i + 1 < line.len && line.data[i + 1] == '[') {
            isize rb = note_exp_find_delim(line, i + 2, STR("]("));
            isize rp = (rb > i + 1) ? note_exp_find_delim(line, rb + 2, STR(")")) : IDX_NONE;
            if (rp > rb + 1) {
                u8 mf = (u8)(flags | PDF_FL_MUTED);
                pdf_sarr_push_utf8(out, STR("[Image: "), PDF_F_ITAL, mf);
                pdf_sarr_push_utf8(out, str_slice(line, i + 2, rb), PDF_F_ITAL, mf);
                pdf_sarr_push_utf8(out, STR("]"), PDF_F_ITAL, mf);
                i = rp + 1;
                continue;
            }
        }
        if (c == '[') {
            isize rb = note_exp_find_delim(line, i + 1, STR("]("));
            isize rp = (rb > i) ? note_exp_find_delim(line, rb + 2, STR(")")) : IDX_NONE;
            if (rp > rb + 1) {
                pdf_parse_inline(out, str_slice(line, i + 1, rb),
                                 bold, ital, (u8)(flags | PDF_FL_LINK | PDF_FL_UNDER));
                i = rp + 1;
                continue;
            }
        }
        const u8 *p = line.data + i;
        u8 wa = pdf_cp_to_winansi(utf8_next(&p, line.data + line.len));
        if (wa != 0) pdf_sarr_push(out, wa, cur_f, flags);
        i = (isize)(p - line.data);
    }
}

/* ---- Styled Line Wrapping & Drawing ---- */

static void pdf_draw_styled_slice(NoteExpBuf *pg, const PdfStyledCh *items, i32 s, i32 e,
                                  f32 start_x, f32 base_y, f32 sz) {
    f32 x = start_x;
    for (i32 i = s; i < e; ) {
        u8 fid = items[i].font_id;
        u8 fl = items[i].flags;
        i32 j = i;
        f32 rw = 0.0f;
        while (j < e && items[j].font_id == fid && items[j].flags == fl) {
            rw += pdf_wa_char_w(items[j].ch, fid, sz);
            j++;
        }
        if (fl & PDF_FL_HIGHLIGHT) {
            note_exp_buf_fmt(pg, "1.00 0.95 0.63 rg %.2f %.2f %.2f %.2f re f\n",
                             (f64)x, (f64)(base_y - PDF_BG_PAD_Y), (f64)rw, (f64)(sz * PDF_BG_H_MULT));
        } else if (fl & PDF_FL_CODE) {
            note_exp_buf_fmt(pg, "0.94 0.95 0.97 rg %.2f %.2f %.2f %.2f re f\n",
                             (f64)(x - 1.0f), (f64)(base_y - PDF_BG_PAD_Y),
                             (f64)(rw + PDF_DOUBLE), (f64)(sz * PDF_BG_H_MULT));
        }
        if (fl & PDF_FL_LINK) note_exp_buf_cstr(pg, "0.10 0.38 0.70 rg\n");
        else if (fl & PDF_FL_MUTED) note_exp_buf_cstr(pg, "0.38 0.41 0.45 rg\n");
        else note_exp_buf_cstr(pg, "0.10 0.11 0.13 rg\n");

        note_exp_buf_fmt(pg, "BT /F%d %.2f Tf %.2f %.2f Td (", (i32)fid, (f64)sz, (f64)x, (f64)base_y);
        for (i32 k = i; k < j; ++k) pdf_emit_wa_byte(pg, items[k].ch);
        note_exp_buf_cstr(pg, ") Tj ET\n");

        if (fl & PDF_FL_UNDER) {
            note_exp_buf_cstr(pg, (fl & PDF_FL_LINK) ? "0.10 0.38 0.70 RG " : "0.10 0.11 0.13 RG ");
            note_exp_buf_fmt(pg, "0.60 w %.2f %.2f m %.2f %.2f l S\n",
                             (f64)x, (f64)(base_y - PDF_UNDER_DY), (f64)(x + rw), (f64)(base_y - PDF_UNDER_DY));
        }
        if (fl & PDF_FL_STRIKE) {
            f32 sy = base_y + sz * PDF_STRIKE_MULT;
            note_exp_buf_fmt(pg, "0.25 0.25 0.28 RG 0.60 w %.2f %.2f m %.2f %.2f l S\n",
                             (f64)x, (f64)sy, (f64)(x + rw), (f64)sy);
        }
        x += rw;
        i = j;
    }
}

static void pdf_emit_wrapped(PdfWriter *w, Str line, f32 x_off, f32 max_w, f32 sz, f32 lh,
                             b32 bold, b32 ital, u8 flags, i32 align, b32 quote_bar) {
    PdfStyledArr arr = {0};
    pdf_parse_inline(&arr, line, bold, ital, flags);
    if (arr.oom) {
        w->oom = 1;
        os_mem_free(arr.items);
        return;
    }
    i32 pos = 0;
    do {
        pdf_ensure_space(w, lh);
        NoteExpBuf *pg = pdf_cur_page(w);
        if (!pg) break;
        w->cur_y -= lh;
        w->page_has_content = 1;
        f32 base_y = w->cur_y + (lh - sz) * 0.5f;
        if (quote_bar) {
            f32 bx = w->margin_l + PDF_QUOTE_BAR_OFF;
            note_exp_buf_fmt(pg, "0.70 0.74 0.80 RG 2.00 w %.2f %.2f m %.2f %.2f l S\n",
                             (f64)bx, (f64)w->cur_y, (f64)bx, (f64)(w->cur_y + lh));
        }
        if (arr.len == 0) break;
        i32 ls = pos;
        i32 last_sp = IDX_NONE;
        f32 lw = 0.0f;
        i32 i = ls;
        while (i < arr.len) {
            f32 cw = pdf_wa_char_w(arr.items[i].ch, arr.items[i].font_id, sz);
            if (i > ls && lw + cw > max_w) break;
            if (arr.items[i].ch == (u8)PDF_WA_SPACE) last_sp = i;
            lw += cw;
            i++;
        }
        i32 le = (i < arr.len && last_sp > ls) ? last_sp : i;
        pos = (i < arr.len && last_sp > ls) ? (last_sp + 1) : i;
        while (le > ls && arr.items[le - 1].ch == (u8)PDF_WA_SPACE) le--;
        f32 draw_w = 0.0f;
        for (i32 k = ls; k < le; ++k) {
            draw_w += pdf_wa_char_w(arr.items[k].ch, arr.items[k].font_id, sz);
        }
        f32 sx = w->margin_l + x_off;
        if (align == NOTE_EXP_AL_CENTER) sx += f32_max(0.0f, (max_w - draw_w) * 0.5f);
        else if (align == NOTE_EXP_AL_RIGHT) sx += f32_max(0.0f, max_w - draw_w);
        pdf_draw_styled_slice(pg, arr.items, ls, le, sx, base_y, sz);
    } while (pos < arr.len);
    os_mem_free(arr.items);
}

/* ---- Tables, Code Blocks & Checkboxes ---- */

static void pdf_draw_tbl_row(PdfWriter *w, Str cells[NOTE_EXP_TBL_MAX_COLS], i32 ncells,
                             i32 ncols, const i32 aligns[NOTE_EXP_TBL_MAX_COLS], b32 is_hdr) {
    pdf_ensure_space(w, PDF_TBL_ROW_H);
    NoteExpBuf *pg = pdf_cur_page(w);
    if (!pg) return;
    f32 top_y = w->cur_y;
    f32 bot_y = top_y - PDF_TBL_ROW_H;
    w->cur_y = bot_y;
    w->page_has_content = 1;
    f32 col_w = w->content_w / (f32)ncols;
    if (is_hdr) {
        note_exp_buf_fmt(pg, "0.93 0.94 0.96 rg %.2f %.2f %.2f %.2f re f\n",
                         (f64)w->margin_l, (f64)bot_y, (f64)w->content_w, (f64)PDF_TBL_ROW_H);
    }
    note_exp_buf_fmt(pg, "0.75 0.77 0.80 RG 0.50 w %.2f %.2f %.2f %.2f re S\n",
                     (f64)w->margin_l, (f64)bot_y, (f64)w->content_w, (f64)PDF_TBL_ROW_H);
    for (i32 c = 1; c < ncols; ++c) {
        f32 vx = w->margin_l + (f32)c * col_w;
        note_exp_buf_fmt(pg, "%.2f %.2f m %.2f %.2f l S\n", (f64)vx, (f64)bot_y, (f64)vx, (f64)top_y);
    }
    f32 text_y = bot_y + (PDF_TBL_ROW_H - PDF_TBL_FONT_SZ) * 0.5f + 1.0f;
    f32 inner_w = f32_max(1.0f, col_w - PDF_TBL_CELL_PAD * PDF_DOUBLE);
    for (i32 c = 0; c < ncols; ++c) {
        if (c >= ncells || cells[c].len == 0) continue;
        PdfStyledArr arr = {0};
        pdf_parse_inline(&arr, cells[c], is_hdr, 0, 0);
        i32 fit = 0;
        f32 tw = 0.0f;
        while (fit < arr.len) {
            f32 cw = pdf_wa_char_w(arr.items[fit].ch, arr.items[fit].font_id, PDF_TBL_FONT_SZ);
            if (fit > 0 && tw + cw > inner_w) break;
            tw += cw;
            fit++;
        }
        f32 cx = w->margin_l + (f32)c * col_w + PDF_TBL_CELL_PAD;
        if (aligns[c] == NOTE_EXP_AL_CENTER) cx += f32_max(0.0f, (inner_w - tw) * 0.5f);
        else if (aligns[c] == NOTE_EXP_AL_RIGHT) cx += f32_max(0.0f, inner_w - tw);
        pdf_draw_styled_slice(pg, arr.items, 0, fit, cx, text_y, PDF_TBL_FONT_SZ);
        os_mem_free(arr.items);
    }
}

static void pdf_draw_code_line(PdfWriter *w, Str line) {
    f32 max_w = w->content_w - PDF_CODE_PAD_X * PDF_DOUBLE;
    f32 cw = pdf_wa_char_w((u8)'M', PDF_F_MONO, PDF_CODE_SZ);
    i32 max_ch = (cw > 0.0f) ? i32_max(1, (i32)(max_w / cw)) : 1;
    PdfStyledArr arr = {0};
    const u8 *p = line.data;
    const u8 *end = line.data + line.len;
    while (p < end) {
        u32 cp = utf8_next(&p, end);
        if (cp == '\t') {
            for (i32 t = 0; t < PDF_CODE_TAB_SPACES; ++t) pdf_sarr_push(&arr, (u8)PDF_WA_SPACE, PDF_F_MONO, 0);
        } else {
            u8 wa = pdf_cp_to_winansi(cp);
            if (wa) pdf_sarr_push(&arr, wa, PDF_F_MONO, 0);
        }
    }
    i32 pos = 0;
    do {
        pdf_ensure_space(w, PDF_CODE_LH);
        NoteExpBuf *pg = pdf_cur_page(w);
        if (!pg) break;
        w->cur_y -= PDF_CODE_LH;
        w->page_has_content = 1;
        note_exp_buf_fmt(pg, "0.95 0.96 0.97 rg %.2f %.2f %.2f %.2f re f\n",
                         (f64)w->margin_l, (f64)w->cur_y, (f64)w->content_w, (f64)PDF_CODE_LH);
        i32 end_i = i32_min(arr.len, pos + max_ch);
        if (end_i > pos) {
            f32 ty = w->cur_y + (PDF_CODE_LH - PDF_CODE_SZ) * 0.5f + 1.0f;
            pdf_draw_styled_slice(pg, arr.items, pos, end_i, w->margin_l + PDF_CODE_PAD_X, ty, PDF_CODE_SZ);
        }
        pos = end_i;
    } while (pos < arr.len);
    os_mem_free(arr.items);
}

static void pdf_draw_checkbox_glyph(NoteExpBuf *pg, f32 bx, f32 by, b32 checked) {
    note_exp_buf_fmt(pg, "0.35 0.38 0.44 RG 0.80 w %.2f %.2f %.2f %.2f re S\n",
                     (f64)bx, (f64)by, (f64)PDF_CHK_BOX_SZ, (f64)PDF_CHK_BOX_SZ);
    if (checked) {
        f32 x0 = bx + PDF_CHK_PAD;
        f32 y0 = by + PDF_CHK_BOX_SZ * 0.5f;
        f32 x1 = bx + PDF_CHK_BOX_SZ * PDF_CHK_MID_X;
        f32 y1 = by + PDF_CHK_PAD;
        f32 x2 = bx + PDF_CHK_BOX_SZ - PDF_CHK_END_PAD;
        f32 y2 = by + PDF_CHK_BOX_SZ - PDF_CHK_PAD;
        note_exp_buf_fmt(pg, "0.10 0.48 0.28 RG 1.10 w %.2f %.2f m %.2f %.2f l %.2f %.2f l S\n",
                         (f64)x0, (f64)y0, (f64)x1, (f64)y1, (f64)x2, (f64)y2);
    }
}

/* ---- PDF 1.4 Final Assembly with Accurate Xref Table ---- */

static b32 pdf_assemble(PdfWriter *w, u8 **out_bytes, isize *out_len) {
    if (w->oom) return 0;
    if (w->page_count == 0 && !pdf_new_page(w)) return 0;

    i32 n_pages = w->page_count;
    for (i32 p = 0; p < n_pages; ++p) {
        char ftxt[PDF_NUM_PREFIX_CAP];
        cstr_fmt(ftxt, (isize)sizeof(ftxt), "Page %d of %d", p + 1, n_pages);
        f32 fw = 0.0f;
        for (isize k = 0; ftxt[k]; ++k) fw += pdf_wa_char_w((u8)ftxt[k], PDF_F_REG, PDF_FOOTER_SZ);
        f32 fx = (w->page_w - fw) * 0.5f;
        note_exp_buf_fmt(&w->pages[p], "0.48 0.51 0.56 rg BT /F1 %.2f Tf %.2f %.2f Td (%s) Tj ET\n",
                         (f64)PDF_FOOTER_SZ, (f64)fx, (f64)PDF_FOOTER_Y, ftxt);
    }

    i32 total_objs = (PDF_PAGE_FIRST_OBJ - 1) + n_pages * 2;
    i64 *offs = (i64 *)os_mem_calloc((usize)(total_objs + 1), sizeof(i64));
    if (!offs) return 0;

    NoteExpBuf out = {0};
    static const u8 kHdr[] = { '%', 'P', 'D', 'F', '-', '1', '.', '4', '\n', '%', 0xE2, 0xE3, 0xCF, 0xD3, '\n' };
    note_exp_buf_put(&out, kHdr, (isize)sizeof(kHdr));

    offs[PDF_CATALOG_OBJ] = (i64)out.len;
    note_exp_buf_cstr(&out, "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");

    offs[PDF_PAGES_OBJ] = (i64)out.len;
    note_exp_buf_cstr(&out, "2 0 obj\n<< /Type /Pages /Kids [");
    for (i32 p = 0; p < n_pages; ++p) {
        note_exp_buf_fmt(&out, " %d 0 R", PDF_PAGE_FIRST_OBJ + p * 2);
    }
    note_exp_buf_fmt(&out, " ] /Count %d >>\nendobj\n", n_pages);

    static const char *const kFonts[PDF_FONT_OBJ_COUNT] = {
        "Helvetica", "Helvetica-Bold", "Helvetica-Oblique", "Helvetica-BoldOblique", "Courier",
    };
    for (i32 f = 0; f < PDF_FONT_OBJ_COUNT; ++f) {
        i32 oid = PDF_FONT_BASE_OBJ + f;
        offs[oid] = (i64)out.len;
        note_exp_buf_fmt(&out,
                         "%d 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /%s /Encoding /WinAnsiEncoding >>\nendobj\n",
                         oid, kFonts[f]);
    }

    for (i32 p = 0; p < n_pages; ++p) {
        i32 pg_oid = PDF_PAGE_FIRST_OBJ + p * 2;
        i32 st_oid = pg_oid + 1;
        offs[pg_oid] = (i64)out.len;
        note_exp_buf_fmt(&out,
                         "%d 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %.0f %.0f] "
                         "/Resources << /Font << /F1 3 0 R /F2 4 0 R /F3 5 0 R /F4 6 0 R /F5 7 0 R >> >> "
                         "/Contents %d 0 R >>\nendobj\n",
                         pg_oid, (f64)w->page_w, (f64)w->page_h, st_oid);
        offs[st_oid] = (i64)out.len;
        note_exp_buf_fmt(&out, "%d 0 obj\n<< /Length %lld >>\nstream\n", st_oid, (i64)w->pages[p].len);
        note_exp_buf_put(&out, w->pages[p].data, w->pages[p].len);
        note_exp_buf_cstr(&out, "\nendstream\nendobj\n");
    }

    i64 xref_off = (i64)out.len;
    note_exp_buf_fmt(&out, "xref\n0 %d\n0000000000 65535 f \n", total_objs + 1);
    for (i32 id = 1; id <= total_objs; ++id) {
        note_exp_buf_fmt(&out, "%010lld 00000 n \n", offs[id]);
    }
    note_exp_buf_fmt(&out, "trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%lld\n%%%%EOF\n",
                     total_objs + 1, xref_off);

    os_mem_free(offs);
    if (out.oom) {
        note_exp_buf_free(&out);
        return 0;
    }
    *out_bytes = out.data;
    *out_len = out.len;
    return 1;
}

/* ---- Public PDF Exporter Entry Point ---- */

static b32 note_export_write_pdf(const NoteDoc *doc, b32 paper_a4,
                                 f32 margin_l_in, f32 margin_r_in,
                                 u8 **out_bytes, isize *out_len) {
    if (!doc || !out_bytes || !out_len) return 0;
    *out_bytes = 0;
    *out_len = 0;

    u8 *lbuf = (u8 *)os_mem_alloc((usize)NOTE_LINE_READ_CAP);
    u8 *nbuf = (u8 *)os_mem_alloc((usize)NOTE_LINE_READ_CAP);
    if (!lbuf || !nbuf) {
        os_mem_free(lbuf);
        os_mem_free(nbuf);
        return 0;
    }

    PdfWriter w = {0};
    w.page_w = paper_a4 ? PDF_A4_W : PDF_LETTER_W;
    w.page_h = paper_a4 ? PDF_A4_H : PDF_LETTER_H;
    w.margin_l = f32_max(PDF_MARGIN_MIN_PT, (margin_l_in > 0.0f ? margin_l_in : 1.0f) * PDF_PT_PER_IN);
    w.margin_r = f32_max(PDF_MARGIN_MIN_PT, (margin_r_in > 0.0f ? margin_r_in : 1.0f) * PDF_PT_PER_IN);
    if (w.page_w - w.margin_l - w.margin_r < PDF_CONTENT_MIN_W) {
        w.margin_l = PDF_PT_PER_IN;
        w.margin_r = PDF_PT_PER_IN;
    }
    w.margin_t = PDF_PT_PER_IN;
    w.margin_b = PDF_PT_PER_IN;
    w.content_w = w.page_w - w.margin_l - w.margin_r;
    pdf_new_page(&w);

    i64 total_lines = doc_total_lines(doc);
    b32 in_fence = 0;
    u8 fence_ch = 0;
    i32 pending_align = NOTE_EXP_AL_LEFT;
    b32 prev_blank = 1;

    for (i64 ln = 0; ln < total_lines && !w.oom; ++ln) {
        i64 llen = doc_read_line(doc, ln, lbuf, NOTE_LINE_READ_CAP, 0, 0);
        Str line = str_make(lbuf, (isize)llen);

        if (in_fence) {
            u8 close_ch = 0;
            if (note_exp_is_fence(line, &close_ch, 0) && close_ch == fence_ch) {
                in_fence = 0;
                w.cur_y -= PDF_CODE_PAD_Y;
            } else {
                pdf_draw_code_line(&w, line);
            }
            prev_blank = 0;
            continue;
        }
        if (note_exp_is_pagebreak(line)) {
            if (w.page_has_content) pdf_new_page(&w);
            pending_align = NOTE_EXP_AL_LEFT;
            prev_blank = 1;
            continue;
        }
        Str after_align = STR_EMPTY;
        i32 parsed_al = NOTE_EXP_AL_LEFT;
        if (note_exp_parse_align(line, &parsed_al, &after_align)) {
            pending_align = parsed_al;
            if (after_align.len == 0) continue;
            line = after_align;
        }
        Str trimmed = str_trim(line);
        if (trimmed.len == 0) {
            if (!prev_blank && w.page_has_content) w.cur_y -= PDF_PARA_GAP;
            prev_blank = 1;
            continue;
        }
        if (note_exp_is_fence(line, &fence_ch, 0)) {
            in_fence = 1;
            if (w.page_has_content) w.cur_y -= PDF_CODE_PAD_Y;
            prev_blank = 0;
            continue;
        }
        if (note_exp_is_hr(line)) {
            pdf_ensure_space(&w, PDF_RULE_GAP * PDF_DOUBLE);
            NoteExpBuf *pg = pdf_cur_page(&w);
            w.cur_y -= PDF_RULE_GAP;
            if (pg) {
                note_exp_buf_fmt(pg, "0.78 0.80 0.84 RG 0.75 w %.2f %.2f m %.2f %.2f l S\n",
                                 (f64)w.margin_l, (f64)w.cur_y, (f64)(w.margin_l + w.content_w), (f64)w.cur_y);
                w.page_has_content = 1;
            }
            w.cur_y -= PDF_RULE_GAP;
            prev_blank = 0;
            continue;
        }

        Str htxt = STR_EMPTY;
        i32 hlvl = note_exp_heading_level(line, &htxt);
        if (hlvl > 0) {
            f32 hsz = PDF_HEAD_SIZES[hlvl - 1];
            f32 hlh = hsz * PDF_HEAD_LH_MULT;
            if (w.page_has_content) w.cur_y -= PDF_HEAD_TOP_GAP;
            pdf_ensure_space(&w, hlh + PDF_BODY_LH);
            pdf_emit_wrapped(&w, htxt, 0.0f, w.content_w, hsz, hlh, 1, 0, 0, pending_align, 0);
            if (hlvl <= 2) {
                NoteExpBuf *pg = pdf_cur_page(&w);
                if (pg) {
                    f32 ry = w.cur_y - PDF_UNDER_DY;
                    note_exp_buf_fmt(pg, "0.82 0.84 0.88 RG 0.60 w %.2f %.2f m %.2f %.2f l S\n",
                                     (f64)w.margin_l, (f64)ry, (f64)(w.margin_l + w.content_w), (f64)ry);
                }
                w.cur_y -= PDF_HEAD_BOT_GAP;
            }
            w.cur_y -= PDF_HEAD_BOT_GAP;
            pending_align = NOTE_EXP_AL_LEFT;
            prev_blank = 0;
            continue;
        }

        if (ln + 1 < total_lines && str_find(line, STR("|")) >= 0) {
            i64 nlen = doc_read_line(doc, ln + 1, nbuf, NOTE_LINE_READ_CAP, 0, 0);
            i32 ncols = 0;
            i32 aligns[NOTE_EXP_TBL_MAX_COLS];
            mem_zero(aligns, sizeof(aligns));
            if (note_exp_is_tbl_sep(str_make(nbuf, (isize)nlen), &ncols, aligns)) {
                Str cells[NOTE_EXP_TBL_MAX_COLS];
                i32 nh = note_exp_split_tbl(line, cells);
                if (w.page_has_content) w.cur_y -= PDF_PARA_GAP;
                pdf_draw_tbl_row(&w, cells, nh, ncols, aligns, 1);
                ln += 2;
                for (i32 r = 0; ln < total_lines && r < NOTE_EXP_TBL_MAX_ROWS && !w.oom; ++r, ++ln) {
                    i64 rlen = doc_read_line(doc, ln, lbuf, NOTE_LINE_READ_CAP, 0, 0);
                    i32 nc = note_exp_split_tbl(str_make(lbuf, (isize)rlen), cells);
                    if (nc == 0) {
                        ln--;
                        break;
                    }
                    pdf_draw_tbl_row(&w, cells, nc, ncols, aligns, 0);
                }
                if (ln >= total_lines) ln = total_lines - 1;
                w.cur_y -= PDF_PARA_GAP;
                pending_align = NOTE_EXP_AL_LEFT;
                prev_blank = 0;
                continue;
            }
        }

        if (trimmed.data[0] == '>') {
            Str qt = str_slice(trimmed, 1, trimmed.len);
            if (qt.len > 0 && qt.data[0] == ' ') qt = str_slice(qt, 1, qt.len);
            pdf_emit_wrapped(&w, qt, PDF_QUOTE_INDENT, w.content_w - PDF_QUOTE_INDENT,
                             PDF_BODY_SZ, PDF_BODY_LH, 0, 1, PDF_FL_MUTED, pending_align, 1);
            pending_align = NOTE_EXP_AL_LEFT;
            prev_blank = 0;
            continue;
        }

        if ((trimmed.data[0] == '-' || trimmed.data[0] == '*' || trimmed.data[0] == '+') &&
            trimmed.len >= 2 && trimmed.data[1] == ' ') {
            Str body = str_slice(trimmed, 2, trimmed.len);
            b32 checked = 0;
            Str chk_txt = STR_EMPTY;
            b32 is_chk = note_exp_is_checkbox(body, &checked, &chk_txt);
            pdf_ensure_space(&w, PDF_BODY_LH);
            NoteExpBuf *pg = pdf_cur_page(&w);
            if (pg) {
                f32 mark_y = w.cur_y - PDF_BODY_LH + (PDF_BODY_LH - PDF_BODY_SZ) * 0.5f;
                if (is_chk) {
                    pdf_draw_checkbox_glyph(pg, w.margin_l + PDF_CHK_BOX_OFF_X, mark_y, checked);
                    body = chk_txt;
                } else {
                    note_exp_buf_fmt(pg, "0.10 0.11 0.13 rg BT /F1 %.2f Tf %.2f %.2f Td (\\225) Tj ET\n",
                                     (f64)PDF_BODY_SZ, (f64)(w.margin_l + PDF_CHK_BOX_OFF_X), (f64)mark_y);
                }
            }
            pdf_emit_wrapped(&w, body, PDF_LIST_INDENT, w.content_w - PDF_LIST_INDENT,
                             PDF_BODY_SZ, PDF_BODY_LH, 0, 0, 0, NOTE_EXP_AL_LEFT, 0);
            pending_align = NOTE_EXP_AL_LEFT;
            prev_blank = 0;
            continue;
        }

        isize dp = 0;
        if (note_exp_is_num_list(trimmed, &dp)) {
            char pfx[PDF_NUM_PREFIX_CAP];
            cstr_copy(pfx, (isize)sizeof(pfx), str_slice(trimmed, 0, dp + 1));
            pdf_ensure_space(&w, PDF_BODY_LH);
            NoteExpBuf *pg = pdf_cur_page(&w);
            if (pg) {
                f32 mark_y = w.cur_y - PDF_BODY_LH + (PDF_BODY_LH - PDF_BODY_SZ) * 0.5f;
                note_exp_buf_fmt(pg, "0.22 0.24 0.28 rg BT /F1 %.2f Tf %.2f %.2f Td (%s) Tj ET\n",
                                 (f64)PDF_BODY_SZ, (f64)(w.margin_l + PDF_UNDER_DY), (f64)mark_y, pfx);
            }
            pdf_emit_wrapped(&w, str_slice(trimmed, dp + 2, trimmed.len),
                             PDF_LIST_NUM_IND, w.content_w - PDF_LIST_NUM_IND,
                             PDF_BODY_SZ, PDF_BODY_LH, 0, 0, 0, NOTE_EXP_AL_LEFT, 0);
            pending_align = NOTE_EXP_AL_LEFT;
            prev_blank = 0;
            continue;
        }

        pdf_emit_wrapped(&w, line, 0.0f, w.content_w, PDF_BODY_SZ, PDF_BODY_LH,
                         0, 0, 0, pending_align, 0);
        pending_align = NOTE_EXP_AL_LEFT;
        prev_blank = 0;
    }

    b32 ok = pdf_assemble(&w, out_bytes, out_len);
    for (i32 p = 0; p < w.page_count; ++p) note_exp_buf_free(&w.pages[p]);
    os_mem_free(w.pages);
    os_mem_free(lbuf);
    os_mem_free(nbuf);
    return ok;
}

#endif
#endif
