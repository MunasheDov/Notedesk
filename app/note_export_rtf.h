#ifndef NOTE_EXPORT_RTF_H
#ifndef NOTE_EXPORT_COMMON_READY
#include "app/note_export.h"
#else
#define NOTE_EXPORT_RTF_H

/*
 * app/note_export_rtf.h — Pure-C11 RTF 1.5 Writer & Stack-Based RTF-to-Markdown Importer.
 *
 * Writer consumes app/note_prose_ir.h (NoteProseIter + NoteProseInlineIter) to emit
 * valid RTF 1.5 (\rtf1\ansi\ansicpg1252\deff0) with font/color tables, twip page geometry,
 * headings, inline styles, alignments, lists, checkboxes, quotes, code fences, tables,
 * page breaks, and \uN?.
 * Importer uses an iterative stack (depth <= 32, zero recursion) skipping metadata
 * destinations and reconstructing headings, inline styles, alignments, page breaks, and UTF-8.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

enum {
    RTF_TWIPS_PER_IN   = 1440,  RTF_LETTER_W_TW    = 12240, RTF_LETTER_H_TW   = 15840,
    RTF_A4_W_TW        = 11906, RTF_A4_H_TW        = 16838, RTF_MARGIN_MIN_TW = 360,
    RTF_CONTENT_MIN_TW = 2880,  RTF_ASCII_PRINT_LO = 0x20,  RTF_ASCII_PRINT_HI = 0x7E,
    RTF_UNI_S16_MAX    = 0x7FFF, RTF_UNI_MOD       = 65536, RTF_UNI_BMP_MAX   = 0xFFFF,
    RTF_SURR_BASE      = 0x10000, RTF_SURR_HI_START = 0xD800, RTF_SURR_HI_END = 0xDBFF,
    RTF_SURR_LO_START  = 0xDC00, RTF_SURR_LO_END   = 0xDFFF, RTF_SURR_SHIFT   = 10,
    RTF_SURR_MASK      = 0x3FF, RTF_STACK_MAX      = 32,    RTF_WORD_CAP      = 40,
    RTF_FS_DEFAULT     = 22,    RTF_FS_H1_MIN      = 36,    RTF_FS_H2_MIN     = 28,
    RTF_HEX_NIB_SHIFT  = 4,     RTF_WIN1252_LO     = 0x80,  RTF_WIN1252_HI    = 0x9F,
    RTF_WIN1252_COUNT  = 32,    RTF_DEC_BASE       = 10,    RTF_PARAM_CLAMP   = 1000000,
    RTF_HEX_STEP       = 3,
};

enum {
    RTF_ST_BOLD   = 1u << 0,
    RTF_ST_ITAL   = 1u << 1,
    RTF_ST_UNDER  = 1u << 2,
    RTF_ST_STRIKE = 1u << 3,
};

static const i32 kRtfHeadHalfPt[PROSE_MAX_HEAD_LVL] = { 44, 36, 30, 26, 24, 22 };

static const u16 kRtfWin1252[RTF_WIN1252_COUNT] = {
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178,
};

static const u32 RTF_CP_EMDASH = 0x2014u;
static const u32 RTF_CP_ENDASH = 0x2013u;
static const u32 RTF_CP_LSQUO  = 0x2018u;
static const u32 RTF_CP_RSQUO  = 0x2019u;
static const u32 RTF_CP_LDQUO  = 0x201Cu;
static const u32 RTF_CP_RDQUO  = 0x201Du;
static const u32 RTF_CP_BULLET = 0x2022u;

/* ---- RTF 1.5 Writer Helpers ---- */

static void rtf_emit_u16_esc(NoteExpBuf *b, u32 unit) {
    i32 sv = (unit <= (u32)RTF_UNI_S16_MAX) ? (i32)unit : (i32)unit - RTF_UNI_MOD;
    note_exp_buf_fmt(b, "\\u%d?", sv);
}

static void rtf_emit_text(NoteExpBuf *b, Str s) {
    const u8 *p = s.data;
    const u8 *end = s.data + s.len;
    while (p < end) {
        u32 cp = utf8_next(&p, end);
        if (cp == '\\' || cp == '{' || cp == '}') {
            note_exp_buf_char(b, '\\');
            note_exp_buf_char(b, (u8)cp);
        } else if (cp == '\t') {
            note_exp_buf_cstr(b, "\\tab ");
        } else if (cp >= (u32)RTF_ASCII_PRINT_LO && cp <= (u32)RTF_ASCII_PRINT_HI) {
            note_exp_buf_char(b, (u8)cp);
        } else if (cp > (u32)RTF_ASCII_PRINT_HI && cp <= (u32)RTF_UNI_BMP_MAX) {
            rtf_emit_u16_esc(b, cp);
        } else if (cp > (u32)RTF_UNI_BMP_MAX) {
            u32 u = cp - (u32)RTF_SURR_BASE;
            rtf_emit_u16_esc(b, (u32)RTF_SURR_HI_START + (u >> RTF_SURR_SHIFT));
            rtf_emit_u16_esc(b, (u32)RTF_SURR_LO_START + (u & (u32)RTF_SURR_MASK));
        }
    }
}

static void rtf_emit_img_placeholder(NoteExpBuf *b, Str alt) {
    note_exp_buf_cstr(b, "{\\i\\cf2 [Image: ");
    rtf_emit_text(b, alt);
    note_exp_buf_cstr(b, "]}");
}

static void rtf_emit_inline(NoteExpBuf *b, Str line) {
    NoteProseInlineIter it;
    note_prose_inline_init(&it, line);
    NoteProseRun run;
    while (note_prose_inline_next(&it, &run)) {
        if (run.kind == RUN_IMAGE) {
            rtf_emit_img_placeholder(b, run.text);
            continue;
        }
        if (run.flags == 0u) {
            rtf_emit_text(b, run.text);
            continue;
        }
        note_exp_buf_char(b, '{');
        if (run.flags & PROSE_ST_CODE) note_exp_buf_cstr(b, "\\f1\\chshdng0\\chcbpat3");
        if (run.flags & PROSE_ST_LINK) note_exp_buf_cstr(b, "\\cf5\\ul");
        if (run.flags & PROSE_ST_BOLD) note_exp_buf_cstr(b, "\\b");
        if (run.flags & PROSE_ST_ITALIC) note_exp_buf_cstr(b, "\\i");
        if ((run.flags & PROSE_ST_UNDER) && !(run.flags & PROSE_ST_LINK)) note_exp_buf_cstr(b, "\\ul");
        if (run.flags & PROSE_ST_STRIKE) note_exp_buf_cstr(b, "\\strike");
        if (run.flags & PROSE_ST_HIGHLIGHT) note_exp_buf_cstr(b, "\\highlight4");
        note_exp_buf_char(b, ' ');
        rtf_emit_text(b, run.text);
        note_exp_buf_char(b, '}');
    }
}

static const char *rtf_align_cmd(NoteProseAlign al) {
    if (al == PROSE_ALIGN_CENTER) return "\\qc";
    if (al == PROSE_ALIGN_RIGHT) return "\\qr";
    if (al == PROSE_ALIGN_JUSTIFY) return "\\qj";
    return "\\ql";
}

static void rtf_emit_tbl_row(NoteExpBuf *b, Str cells[PROSE_TBL_MAX_COLS], i32 nc, i32 ncols,
                             const NoteProseAlign aligns[PROSE_TBL_MAX_COLS], i32 content_tw, b32 is_hdr) {
    i32 col_tw = content_tw / ncols;
    note_exp_buf_cstr(b, "\\trowd\\trgaph108");
    for (i32 c = 0; c < ncols; ++c) {
        if (is_hdr) note_exp_buf_cstr(b, "\\clcbpat3");
        note_exp_buf_fmt(b, "\\clbrdrt\\brdrs\\brdrw10\\clbrdrl\\brdrs\\brdrw10"
                            "\\clbrdrb\\brdrs\\brdrw10\\clbrdrr\\brdrs\\brdrw10\\cellx%d",
                         col_tw * (c + 1));
    }
    note_exp_buf_char(b, '\n');
    for (i32 c = 0; c < ncols; ++c) {
        note_exp_buf_fmt(b, "\\pard\\intbl%s\\f0\\fs20\\cf1%s ",
                         rtf_align_cmd(aligns[c]), is_hdr ? "\\b" : "");
        if (c < nc && cells[c].len > 0) rtf_emit_inline(b, cells[c]);
        note_exp_buf_cstr(b, is_hdr ? "\\b0\\cell" : "\\cell");
    }
    note_exp_buf_cstr(b, "\\row\n");
}

/* ---- Public RTF 1.5 Writer ---- */

static b32 note_export_write_rtf(const NoteDoc *doc, b32 paper_a4,
                                 f32 margin_l_in, f32 margin_r_in,
                                 u8 **out_bytes, isize *out_len) {
    if (!doc || !out_bytes || !out_len) return 0;
    *out_bytes = 0;
    *out_len = 0;

    ArenaTemp scratch = scratch_begin(0, 0);

    i32 pw = paper_a4 ? RTF_A4_W_TW : RTF_LETTER_W_TW;
    i32 ph = paper_a4 ? RTF_A4_H_TW : RTF_LETTER_H_TW;
    i32 ml = i32_max(RTF_MARGIN_MIN_TW,
                     (i32)((margin_l_in > 0.0f ? margin_l_in : 1.0f) * (f32)RTF_TWIPS_PER_IN));
    i32 mr = i32_max(RTF_MARGIN_MIN_TW,
                     (i32)((margin_r_in > 0.0f ? margin_r_in : 1.0f) * (f32)RTF_TWIPS_PER_IN));
    if (pw - ml - mr < RTF_CONTENT_MIN_TW) {
        ml = RTF_TWIPS_PER_IN;
        mr = RTF_TWIPS_PER_IN;
    }
    i32 content_tw = pw - ml - mr;

    NoteExpBuf out = {0};
    note_exp_buf_cstr(&out,
                      "{\\rtf1\\ansi\\ansicpg1252\\deff0\\nouicompat\n"
                      "{\\fonttbl{\\f0\\fswiss\\fcharset0 Calibri;}{\\f1\\fmodern\\fcharset0 Consolas;}}\n"
                      "{\\colortbl;\\red24\\green24\\blue28;\\red105\\green112\\blue120;"
                      "\\red240\\green242\\blue245;\\red255\\green243\\blue160;\\red25\\green98\\blue176;}\n");
    note_exp_buf_fmt(&out, "\\paperw%d\\paperh%d\\margl%d\\margr%d\\margt%d\\margb%d\\viewkind4\\uc1\n",
                     pw, ph, ml, mr, RTF_TWIPS_PER_IN, RTF_TWIPS_PER_IN);

    NoteProseIter it;
    note_prose_iter_begin(&it, scratch.arena, doc);
    NoteProseBlock blk;

    while (!out.oom && note_prose_iter_next(&it, &blk)) {
        if (blk.kind == PROSE_BLANK) {
            note_exp_buf_cstr(&out, "\\pard\\sa80\\par\n");
        } else if (blk.kind == PROSE_PAGEBREAK) {
            note_exp_buf_cstr(&out, "\\page\\par\n");
        } else if (blk.kind == PROSE_HR) {
            note_exp_buf_cstr(&out, "\\pard\\brdrb\\brdrs\\brdrw10\\brsp20\\sa120 \\par\n");
        } else if (blk.kind == PROSE_CODE_FENCE) {
            for (i64 cl = blk.start_line; cl < blk.end_line && !out.oom; ++cl) {
                note_exp_buf_cstr(&out, "\\pard\\li360\\ri360\\cbpat3\\f1\\fs19\\cf1 ");
                rtf_emit_text(&out, note_prose_read_line(&it, cl));
                note_exp_buf_cstr(&out, "\\par\n");
            }
        } else if (blk.kind == PROSE_HEADING) {
            note_exp_buf_fmt(&out, "\\pard%s\\sb200\\sa100\\keepn\\f0\\cf1\\b\\fs%d ",
                             rtf_align_cmd(blk.align), kRtfHeadHalfPt[blk.heading_level - 1]);
            rtf_emit_inline(&out, blk.text);
            note_exp_buf_cstr(&out, "\\b0\\fs22\\par\n");
        } else if (blk.kind == PROSE_TABLE) {
            Str cells[PROSE_TBL_MAX_COLS];
            i32 nh = note_prose_tbl_row(&it, blk.start_line, cells);
            rtf_emit_tbl_row(&out, cells, nh, blk.tbl_cols, blk.tbl_aligns, content_tw, 1);
            for (i64 r = blk.tbl_body_start; r < blk.end_line && !out.oom; ++r) {
                i32 nc = note_prose_tbl_row(&it, r, cells);
                rtf_emit_tbl_row(&out, cells, nc, blk.tbl_cols, blk.tbl_aligns, content_tw, 0);
            }
        } else if (blk.kind == PROSE_IMAGE) {
            note_exp_buf_fmt(&out, "\\pard%s\\sa100\\f0\\fs22\\cf1 ", rtf_align_cmd(blk.align));
            rtf_emit_img_placeholder(&out, blk.img_alt);
            note_exp_buf_cstr(&out, "\\par\n");
        } else if (blk.kind == PROSE_QUOTE) {
            note_exp_buf_fmt(&out, "\\pard%s\\li540\\brdrl\\brdrs\\brdrw20\\brsp120\\sa80\\f0\\fs22\\cf2\\i ",
                             rtf_align_cmd(blk.align));
            rtf_emit_inline(&out, blk.text);
            note_exp_buf_cstr(&out, "\\i0\\cf1\\par\n");
        } else if (blk.kind == PROSE_LIST_ITEM) {
            if (blk.list_ordered) {
                note_exp_buf_cstr(&out, "\\pard\\li420\\fi-300\\sa60\\f0\\fs22\\cf1 ");
                rtf_emit_text(&out, blk.list_marker);
                note_exp_buf_char(&out, ' ');
            } else {
                note_exp_buf_cstr(&out, "\\pard\\li360\\fi-240\\sa60\\f0\\fs22\\cf1 ");
                if (blk.is_checkbox) {
                    note_exp_buf_cstr(&out, blk.checked ? "\\u9745? " : "\\u9744? ");
                } else {
                    note_exp_buf_cstr(&out, "\\u8226? ");
                }
            }
            rtf_emit_inline(&out, blk.text);
            note_exp_buf_cstr(&out, "\\par\n");
        } else {
            note_exp_buf_fmt(&out, "\\pard%s\\sa100\\f0\\fs22\\cf1 ", rtf_align_cmd(blk.align));
            rtf_emit_inline(&out, blk.text);
            note_exp_buf_cstr(&out, "\\par\n");
        }
    }

    note_exp_buf_cstr(&out, "}\n");
    scratch_end(scratch);
    return note_exp_buf_finish(&out, out_bytes, out_len);
}

/* ---- Stack-Based RTF-to-Markdown Importer (Zero Recursion) ---- */

typedef struct {
    u8  styles;
    u8  align;
    u8  skip;
    i16 fs;
    i16 uc;
} RtfState;

typedef struct {
    NoteExpBuf plain;
    NoteExpBuf styled;
    u8         open_styles;
    u8         align;
    b32        has_nonws;
    b32        all_bold;
    i16        max_fs;
    b32        has_any;
} RtfPara;

static void rtf_para_close_styles(RtfPara *p, u8 target) {
    if ((p->open_styles & RTF_ST_STRIKE) && !(target & RTF_ST_STRIKE)) {
        note_exp_buf_cstr(&p->styled, "~~");
        p->open_styles &= (u8)~RTF_ST_STRIKE;
    }
    if ((p->open_styles & RTF_ST_UNDER) && !(target & RTF_ST_UNDER)) {
        note_exp_buf_cstr(&p->styled, "</u>");
        p->open_styles &= (u8)~RTF_ST_UNDER;
    }
    if ((p->open_styles & RTF_ST_ITAL) && !(target & RTF_ST_ITAL)) {
        note_exp_buf_char(&p->styled, '*');
        p->open_styles &= (u8)~RTF_ST_ITAL;
    }
    if ((p->open_styles & RTF_ST_BOLD) && !(target & RTF_ST_BOLD)) {
        note_exp_buf_cstr(&p->styled, "**");
        p->open_styles &= (u8)~RTF_ST_BOLD;
    }
}

static void rtf_para_sync_styles(RtfPara *p, u8 want) {
    if (p->open_styles == want) return;
    rtf_para_close_styles(p, want);
    if ((want & RTF_ST_BOLD) && !(p->open_styles & RTF_ST_BOLD)) {
        note_exp_buf_cstr(&p->styled, "**");
        p->open_styles |= RTF_ST_BOLD;
    }
    if ((want & RTF_ST_ITAL) && !(p->open_styles & RTF_ST_ITAL)) {
        note_exp_buf_char(&p->styled, '*');
        p->open_styles |= RTF_ST_ITAL;
    }
    if ((want & RTF_ST_UNDER) && !(p->open_styles & RTF_ST_UNDER)) {
        note_exp_buf_cstr(&p->styled, "<u>");
        p->open_styles |= RTF_ST_UNDER;
    }
    if ((want & RTF_ST_STRIKE) && !(p->open_styles & RTF_ST_STRIKE)) {
        note_exp_buf_cstr(&p->styled, "~~");
        p->open_styles |= RTF_ST_STRIKE;
    }
}

static void rtf_para_emit_cp(RtfPara *p, const RtfState *st, u32 cp) {
    u8 u8b[UTF8_LEN_4];
    isize n = utf8_encode(cp, u8b);
    b32 is_ws = (cp == ' ' || cp == '\t');
    if (!p->has_any) {
        p->align = st->align;
        p->all_bold = 1;
        p->max_fs = 0;
        p->has_any = 1;
    }
    if (!is_ws) {
        p->has_nonws = 1;
        if (!(st->styles & RTF_ST_BOLD)) p->all_bold = 0;
        if (st->fs > p->max_fs) p->max_fs = st->fs;
        rtf_para_sync_styles(p, st->styles);
    } else {
        rtf_para_close_styles(p, st->styles);
    }
    note_exp_buf_put(&p->plain, u8b, n);
    note_exp_buf_put(&p->styled, u8b, n);
}

static void rtf_para_flush(NoteExpBuf *md, RtfPara *p, b32 emit_nl) {
    rtf_para_close_styles(p, 0);
    if (p->has_nonws) {
        if (p->align == PROSE_ALIGN_CENTER) note_exp_buf_cstr(md, "<!-- align:center -->\n");
        else if (p->align == PROSE_ALIGN_RIGHT) note_exp_buf_cstr(md, "<!-- align:right -->\n");
        else if (p->align == PROSE_ALIGN_JUSTIFY) note_exp_buf_cstr(md, "<!-- align:justify -->\n");

        if (p->all_bold && p->max_fs >= RTF_FS_H1_MIN) {
            note_exp_buf_cstr(md, "# ");
            note_exp_buf_put(md, p->plain.data, p->plain.len);
        } else if (p->all_bold && p->max_fs >= RTF_FS_H2_MIN) {
            note_exp_buf_cstr(md, "## ");
            note_exp_buf_put(md, p->plain.data, p->plain.len);
        } else {
            note_exp_buf_put(md, p->styled.data, p->styled.len);
        }
    }
    if (emit_nl) note_exp_buf_char(md, '\n');
    p->plain.len = 0;
    p->styled.len = 0;
    p->open_styles = 0;
    p->align = PROSE_ALIGN_LEFT;
    p->has_nonws = 0;
    p->all_bold = 1;
    p->max_fs = 0;
    p->has_any = 0;
}

static b32 rtf_is_skip_dest(Str w) {
    static const char *const kSkip[] = {
        "fonttbl", "colortbl", "stylesheet", "info", "pict", "header", "footer",
        "headerl", "headerr", "headerf", "footerl", "footerr", "footerf",
        "listtable", "listoverridetable", "revtbl", "generator", "object", "xmlnstbl",
    };
    for (isize k = 0; k < countof(kSkip); ++k) {
        if (str_eq_cstr(w, kSkip[k])) return 1;
    }
    return 0;
}

b32 note_rtf_to_markdown(Arena *a, Str rtf_bytes, Str *out_md) {
    if (!a || !out_md) return 0;
    *out_md = STR_EMPTY;
    if (!str_starts_with(str_trim(rtf_bytes), STR("{\\rtf"))) return 0;

    RtfState stack[RTF_STACK_MAX];
    mem_zero(stack, sizeof(stack));
    i32 depth = 0;
    stack[0].fs = RTF_FS_DEFAULT;
    stack[0].uc = 1;

    NoteExpBuf md = {0};
    RtfPara para = {0};
    para.all_bold = 1;

    isize i = 0;
    isize len = rtf_bytes.len;
    const u8 *d = rtf_bytes.data;
    i32 skip_fallback = 0;
    i32 overflow_depth = 0;
    i32 tbl_cols = 0;
    i32 tbl_rows = 0;
    u32 pending_hi_surr = 0;

    while (i < len && !md.oom) {
        u8 c = d[i];
        RtfState *st = &stack[depth];

        if (c == '{') {
            if (depth + 1 < RTF_STACK_MAX) {
                stack[depth + 1] = stack[depth];
                depth++;
            } else {
                overflow_depth++;
            }
            i++;
            continue;
        }
        if (c == '}') {
            if (overflow_depth > 0) overflow_depth--;
            else if (depth > 0) depth--;
            i++;
            continue;
        }
        if (c == '\r' || c == '\n') {
            i++;
            continue;
        }
        if (c == '\\') {
            i++;
            if (i >= len) break;
            u8 nc = d[i];
            if (nc == '*') {
                st->skip = 1;
                i++;
                continue;
            }
            if (nc == '\'' && i + 2 < len) {
                i32 hi = str_hex_val(d[i + 1]);
                i32 lo = str_hex_val(d[i + 2]);
                i += RTF_HEX_STEP;
                if (hi >= 0 && lo >= 0) {
                    if (skip_fallback > 0) {
                        skip_fallback--;
                    } else if (!st->skip) {
                        u32 bval = (u32)((hi << RTF_HEX_NIB_SHIFT) | lo);
                        u32 cp = (bval >= (u32)RTF_WIN1252_LO && bval <= (u32)RTF_WIN1252_HI)
                                 ? (u32)kRtfWin1252[bval - (u32)RTF_WIN1252_LO] : bval;
                        rtf_para_emit_cp(&para, st, cp);
                    }
                }
                continue;
            }
            if (!ascii_is_alpha(nc)) {
                i++;
                if (st->skip) continue;
                if (nc == '\\' || nc == '{' || nc == '}') rtf_para_emit_cp(&para, st, (u32)nc);
                else if (nc == '~') rtf_para_emit_cp(&para, st, ' ');
                else if (nc == '_') rtf_para_emit_cp(&para, st, '-');
                continue;
            }

            char word[RTF_WORD_CAP];
            i32 wlen = 0;
            while (i < len && ascii_is_alpha(d[i])) {
                if (wlen + 1 < RTF_WORD_CAP) word[wlen++] = (char)d[i];
                i++;
            }
            word[wlen] = 0;
            b32 has_param = 0;
            i32 param = 0;
            if (i < len && (d[i] == '-' || ascii_is_digit(d[i]))) {
                has_param = 1;
                b32 neg = 0;
                if (d[i] == '-') {
                    neg = 1;
                    i++;
                }
                while (i < len && ascii_is_digit(d[i])) {
                    if (param < RTF_PARAM_CLAMP) param = param * RTF_DEC_BASE + (i32)(d[i] - '0');
                    i++;
                }
                if (neg) param = -param;
            }
            if (i < len && d[i] == ' ') i++;

            Str ws = str_make(word, wlen);
            if (rtf_is_skip_dest(ws)) {
                st->skip = 1;
                continue;
            }
            if (st->skip) continue;

            if (str_eq(ws, STR("par")) || str_eq(ws, STR("line"))) {
                rtf_para_flush(&md, &para, 1);
            } else if (str_eq(ws, STR("cell"))) {
                rtf_para_close_styles(&para, 0);
                if (tbl_cols == 0) note_exp_buf_cstr(&md, "| ");
                else note_exp_buf_cstr(&md, " | ");
                if (para.styled.len > 0) note_exp_buf_put(&md, para.styled.data, para.styled.len);
                para.plain.len = 0;
                para.styled.len = 0;
                para.open_styles = 0;
                para.has_nonws = 0;
                para.all_bold = 1;
                para.max_fs = 0;
                para.has_any = 0;
                tbl_cols++;
            } else if (str_eq(ws, STR("row"))) {
                if (tbl_cols > 0) {
                    note_exp_buf_cstr(&md, " |\n");
                    if (tbl_rows == 0) {
                        note_exp_buf_char(&md, '|');
                        for (i32 tc = 0; tc < tbl_cols; ++tc) note_exp_buf_cstr(&md, " --- |");
                        note_exp_buf_char(&md, '\n');
                    }
                    tbl_rows++;
                    tbl_cols = 0;
                }
            } else if (str_eq(ws, STR("trowd"))) {
                tbl_cols = 0;
            } else if (str_eq(ws, STR("tab"))) {
                rtf_para_emit_cp(&para, st, '\t');
            } else if (str_eq(ws, STR("page"))) {
                if (para.has_nonws) rtf_para_flush(&md, &para, 1);
                note_exp_buf_cstr(&md, "<!-- pagebreak -->\n");
            } else if (str_eq(ws, STR("pard"))) {
                st->align = PROSE_ALIGN_LEFT;
            } else if (str_eq(ws, STR("plain"))) {
                st->styles = 0;
                st->fs = RTF_FS_DEFAULT;
            } else if (str_eq(ws, STR("b"))) {
                if (has_param && param == 0) st->styles &= (u8)~RTF_ST_BOLD;
                else st->styles |= RTF_ST_BOLD;
            } else if (str_eq(ws, STR("i"))) {
                if (has_param && param == 0) st->styles &= (u8)~RTF_ST_ITAL;
                else st->styles |= RTF_ST_ITAL;
            } else if (str_eq(ws, STR("ul"))) {
                if (has_param && param == 0) st->styles &= (u8)~RTF_ST_UNDER;
                else st->styles |= RTF_ST_UNDER;
            } else if (str_eq(ws, STR("ulnone"))) {
                st->styles &= (u8)~RTF_ST_UNDER;
            } else if (str_eq(ws, STR("strike"))) {
                if (has_param && param == 0) st->styles &= (u8)~RTF_ST_STRIKE;
                else st->styles |= RTF_ST_STRIKE;
            } else if (str_eq(ws, STR("fs")) && has_param && param > 0) {
                st->fs = (i16)i32_min(param, RTF_UNI_S16_MAX);
            } else if (str_eq(ws, STR("uc")) && has_param && param >= 0) {
                st->uc = (i16)i32_min(param, RTF_STACK_MAX);
            } else if (str_eq(ws, STR("ql")) || str_eq(ws, STR("qc")) ||
                       str_eq(ws, STR("qr")) || str_eq(ws, STR("qj"))) {
                u8 al = (ws.data[1] == 'c') ? PROSE_ALIGN_CENTER
                        : ((ws.data[1] == 'r') ? PROSE_ALIGN_RIGHT
                        : ((ws.data[1] == 'j') ? PROSE_ALIGN_JUSTIFY : PROSE_ALIGN_LEFT));
                st->align = al;
                if (!para.has_nonws) para.align = al;
            } else if (str_eq(ws, STR("u")) && has_param) {
                u32 cp = (param < 0) ? (u32)(param + RTF_UNI_MOD) : (u32)param;
                if (cp >= (u32)RTF_SURR_HI_START && cp <= (u32)RTF_SURR_HI_END) {
                    pending_hi_surr = cp;
                } else if (pending_hi_surr != 0 && cp >= (u32)RTF_SURR_LO_START && cp <= (u32)RTF_SURR_LO_END) {
                    u32 full = (u32)RTF_SURR_BASE +
                               (((pending_hi_surr - (u32)RTF_SURR_HI_START) << RTF_SURR_SHIFT) |
                                (cp - (u32)RTF_SURR_LO_START));
                    pending_hi_surr = 0;
                    rtf_para_emit_cp(&para, st, full);
                } else {
                    pending_hi_surr = 0;
                    rtf_para_emit_cp(&para, st, cp);
                }
                skip_fallback = (i32)st->uc;
            } else if (str_eq(ws, STR("emdash"))) {
                rtf_para_emit_cp(&para, st, RTF_CP_EMDASH);
            } else if (str_eq(ws, STR("endash"))) {
                rtf_para_emit_cp(&para, st, RTF_CP_ENDASH);
            } else if (str_eq(ws, STR("lquote"))) {
                rtf_para_emit_cp(&para, st, RTF_CP_LSQUO);
            } else if (str_eq(ws, STR("rquote"))) {
                rtf_para_emit_cp(&para, st, RTF_CP_RSQUO);
            } else if (str_eq(ws, STR("ldblquote"))) {
                rtf_para_emit_cp(&para, st, RTF_CP_LDQUO);
            } else if (str_eq(ws, STR("rdblquote"))) {
                rtf_para_emit_cp(&para, st, RTF_CP_RDQUO);
            } else if (str_eq(ws, STR("bullet"))) {
                rtf_para_emit_cp(&para, st, RTF_CP_BULLET);
            }
            continue;
        }

        i++;
        if (skip_fallback > 0) {
            skip_fallback--;
            continue;
        }
        if (st->skip) continue;
        u32 cp = (c >= (u8)RTF_WIN1252_LO && c <= (u8)RTF_WIN1252_HI)
                 ? (u32)kRtfWin1252[c - (u8)RTF_WIN1252_LO] : (u32)c;
        rtf_para_emit_cp(&para, st, cp);
    }

    if (para.has_nonws) rtf_para_flush(&md, &para, 0);
    note_exp_buf_free(&para.plain);
    note_exp_buf_free(&para.styled);

    if (md.oom) {
        note_exp_buf_free(&md);
        return 0;
    }
    *out_md = (md.len > 0) ? str_clone(a, str_make(md.data, md.len)) : STR_EMPTY;
    note_exp_buf_free(&md);
    return 1;
}

#endif
#endif
