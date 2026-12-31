/*
 * app/note_wrap.c — Intelligent CJK-Aware Word Wrap & Tab-Aware Text Measurement (Pure C11).
 * Zero libc, zero OS headers, zero recursion, O(N) bounded loops.
 */

#include "app/note_wrap.h"

enum {
    NOTE_ASCII_CTRL_LIMIT  = 0x20u,
    NOTE_ASCII_PRINT_MAX   = 0x7Eu,
    NOTE_ASCII_DEL         = 0x7Fu,
    NOTE_CP_MID_DOT        = 0x00B7u,
    NOTE_SPACE_FALLBACK_DV = 2,
    NOTE_MID_SCALE         = 2,

    /* Strict RFC 3629 UTF-8 byte ranges */
    NOTE_UTF8_2B_MIN       = 0xC2u,
    NOTE_UTF8_2B_MAX       = 0xDFu,
    NOTE_UTF8_3B_MIN       = 0xE0u,
    NOTE_UTF8_3B_MAX       = 0xEFu,
    NOTE_UTF8_3B_E0_MIN    = 0xA0u,
    NOTE_UTF8_3B_SURR      = 0xEDu,
    NOTE_UTF8_4B_MIN       = 0xF0u,
    NOTE_UTF8_4B_MAX       = 0xF4u,
    NOTE_UTF8_4B_F0_MIN    = 0x90u,
    NOTE_UTF8_BYTE3_OFF    = 3,

    /* Unicode CJK / Kana / Hangul / Fullwidth blocks */
    NOTE_CP_HANGUL_JAMO_LO = 0x1100u,
    NOTE_CP_HANGUL_JAMO_HI = 0x11FFu,
    NOTE_CP_CJK_SYM_LO     = 0x3000u,
    NOTE_CP_CJK_SYM_HI     = 0x303Fu,
    NOTE_CP_HIRAGANA_LO    = 0x3040u,
    NOTE_CP_HIRAGANA_HI    = 0x309Fu,
    NOTE_CP_KATAKANA_LO    = 0x30A0u,
    NOTE_CP_KATAKANA_HI    = 0x30FFu,
    NOTE_CP_HANGUL_CMP_LO  = 0x3130u,
    NOTE_CP_HANGUL_CMP_HI  = 0x318Fu,
    NOTE_CP_KATA_EXT_LO    = 0x31F0u,
    NOTE_CP_KATA_EXT_HI    = 0x31FFu,
    NOTE_CP_CJK_EXTA_LO    = 0x3400u,
    NOTE_CP_CJK_EXTA_HI    = 0x4DBFu,
    NOTE_CP_CJK_UNIF_LO    = 0x4E00u,
    NOTE_CP_CJK_UNIF_HI    = 0x9FFFu,
    NOTE_CP_HANGUL_SYL_LO  = 0xAC00u,
    NOTE_CP_HANGUL_SYL_HI  = 0xD7AFu,
    NOTE_CP_CJK_COMP_LO    = 0xF900u,
    NOTE_CP_CJK_COMP_HI    = 0xFAFFu,
    NOTE_CP_FULLWIDTH_LO   = 0xFF00u,
    NOTE_CP_FULLWIDTH_HI   = 0xFFEFu,
    NOTE_CP_CJK_EXTB_LO    = 0x20000u,
    NOTE_CP_CJK_EXTB_HI    = 0x2A6DFu,

    /* Ideographic whitespace */
    NOTE_CP_IDEO_SPACE     = 0x3000u,

    /* CJK Kinsoku prohibited line-start (closing/small kana/punctuation) */
    NOTE_CP_IDEO_COMMA     = 0x3001u,
    NOTE_CP_IDEO_STOP      = 0x3002u,
    NOTE_CP_IDEO_ITER      = 0x3005u,
    NOTE_CP_R_ANGLE        = 0x3009u,
    NOTE_CP_R_DBL_ANGLE    = 0x300Bu,
    NOTE_CP_R_CORNER       = 0x300Du,
    NOTE_CP_R_W_CORNER     = 0x300Fu,
    NOTE_CP_R_LENTICULAR   = 0x3011u,
    NOTE_CP_R_TORTOISE     = 0x3015u,
    NOTE_CP_HIRA_SMALL_A   = 0x3041u,
    NOTE_CP_HIRA_SMALL_I   = 0x3043u,
    NOTE_CP_HIRA_SMALL_U   = 0x3045u,
    NOTE_CP_HIRA_SMALL_E   = 0x3047u,
    NOTE_CP_HIRA_SMALL_O   = 0x3049u,
    NOTE_CP_HIRA_SMALL_TSU = 0x3063u,
    NOTE_CP_HIRA_SMALL_YA  = 0x3083u,
    NOTE_CP_HIRA_SMALL_YU  = 0x3085u,
    NOTE_CP_HIRA_SMALL_YO  = 0x3087u,
    NOTE_CP_KATA_SMALL_A   = 0x30A1u,
    NOTE_CP_KATA_SMALL_I   = 0x30A3u,
    NOTE_CP_KATA_SMALL_U   = 0x30A5u,
    NOTE_CP_KATA_SMALL_E   = 0x30A7u,
    NOTE_CP_KATA_SMALL_O   = 0x30A9u,
    NOTE_CP_KATA_SMALL_TSU = 0x30C3u,
    NOTE_CP_KATA_SMALL_YA  = 0x30E3u,
    NOTE_CP_KATA_SMALL_YU  = 0x30E5u,
    NOTE_CP_KATA_SMALL_YO  = 0x30E7u,
    NOTE_CP_KATA_MID_DOT   = 0x30FBu,
    NOTE_CP_PROLONGED_MARK = 0x30FCu,
    NOTE_CP_FW_EXCL        = 0xFF01u,
    NOTE_CP_FW_R_PAREN     = 0xFF09u,
    NOTE_CP_FW_COMMA       = 0xFF0Cu,
    NOTE_CP_FW_STOP        = 0xFF0Eu,
    NOTE_CP_FW_COLON       = 0xFF1Au,
    NOTE_CP_FW_SEMI        = 0xFF1Bu,
    NOTE_CP_FW_QUEST       = 0xFF1Fu,
    NOTE_CP_FW_R_BRACE     = 0xFF5Du,

    /* CJK Kinsoku prohibited line-end (opening brackets/currency) */
    NOTE_CP_L_ANGLE        = 0x3008u,
    NOTE_CP_L_DBL_ANGLE    = 0x300Au,
    NOTE_CP_L_CORNER       = 0x300Cu,
    NOTE_CP_L_W_CORNER     = 0x300Eu,
    NOTE_CP_L_LENTICULAR   = 0x3010u,
    NOTE_CP_L_TORTOISE     = 0x3014u,
    NOTE_CP_FW_DOLLAR      = 0xFF04u,
    NOTE_CP_FW_L_PAREN     = 0xFF08u,
    NOTE_CP_FW_L_BRACE     = 0xFF5Bu,
    NOTE_CP_FW_YEN         = 0xFFE5u,
};

b32 note_cp_is_cjk(u32 cp) {
    if (cp >= NOTE_CP_CJK_UNIF_LO && cp <= NOTE_CP_CJK_UNIF_HI) return 1;
    if (cp >= NOTE_CP_CJK_EXTA_LO && cp <= NOTE_CP_CJK_EXTA_HI) return 1;
    if (cp >= NOTE_CP_CJK_EXTB_LO && cp <= NOTE_CP_CJK_EXTB_HI) return 1;
    if (cp >= NOTE_CP_CJK_SYM_LO && cp <= NOTE_CP_KATAKANA_HI) return 1;
    if (cp >= NOTE_CP_KATA_EXT_LO && cp <= NOTE_CP_KATA_EXT_HI) return 1;
    if (cp >= NOTE_CP_HANGUL_SYL_LO && cp <= NOTE_CP_HANGUL_SYL_HI) return 1;
    if (cp >= NOTE_CP_HANGUL_JAMO_LO && cp <= NOTE_CP_HANGUL_JAMO_HI) return 1;
    if (cp >= NOTE_CP_HANGUL_CMP_LO && cp <= NOTE_CP_HANGUL_CMP_HI) return 1;
    if (cp >= NOTE_CP_FULLWIDTH_LO && cp <= NOTE_CP_FULLWIDTH_HI) return 1;
    if (cp >= NOTE_CP_CJK_COMP_LO && cp <= NOTE_CP_CJK_COMP_HI) return 1;
    return 0;
}

b32 note_cp_is_cjk_no_start(u32 cp) {
    switch (cp) {
    case NOTE_CP_IDEO_COMMA:
    case NOTE_CP_IDEO_STOP:
    case NOTE_CP_IDEO_ITER:
    case NOTE_CP_R_ANGLE:
    case NOTE_CP_R_DBL_ANGLE:
    case NOTE_CP_R_CORNER:
    case NOTE_CP_R_W_CORNER:
    case NOTE_CP_R_LENTICULAR:
    case NOTE_CP_R_TORTOISE:
    case NOTE_CP_HIRA_SMALL_A:
    case NOTE_CP_HIRA_SMALL_I:
    case NOTE_CP_HIRA_SMALL_U:
    case NOTE_CP_HIRA_SMALL_E:
    case NOTE_CP_HIRA_SMALL_O:
    case NOTE_CP_HIRA_SMALL_TSU:
    case NOTE_CP_HIRA_SMALL_YA:
    case NOTE_CP_HIRA_SMALL_YU:
    case NOTE_CP_HIRA_SMALL_YO:
    case NOTE_CP_KATA_SMALL_A:
    case NOTE_CP_KATA_SMALL_I:
    case NOTE_CP_KATA_SMALL_U:
    case NOTE_CP_KATA_SMALL_E:
    case NOTE_CP_KATA_SMALL_O:
    case NOTE_CP_KATA_SMALL_TSU:
    case NOTE_CP_KATA_SMALL_YA:
    case NOTE_CP_KATA_SMALL_YU:
    case NOTE_CP_KATA_SMALL_YO:
    case NOTE_CP_KATA_MID_DOT:
    case NOTE_CP_PROLONGED_MARK:
    case NOTE_CP_FW_EXCL:
    case NOTE_CP_FW_R_PAREN:
    case NOTE_CP_FW_COMMA:
    case NOTE_CP_FW_STOP:
    case NOTE_CP_FW_COLON:
    case NOTE_CP_FW_SEMI:
    case NOTE_CP_FW_QUEST:
    case NOTE_CP_FW_R_BRACE:
        return 1;
    default:
        return 0;
    }
}

b32 note_cp_is_cjk_no_end(u32 cp) {
    switch (cp) {
    case NOTE_CP_L_ANGLE:
    case NOTE_CP_L_DBL_ANGLE:
    case NOTE_CP_L_CORNER:
    case NOTE_CP_L_W_CORNER:
    case NOTE_CP_L_LENTICULAR:
    case NOTE_CP_L_TORTOISE:
    case NOTE_CP_FW_DOLLAR:
    case NOTE_CP_FW_L_PAREN:
    case NOTE_CP_FW_L_BRACE:
    case NOTE_CP_FW_YEN:
        return 1;
    default:
        return 0;
    }
}

static b32 note_cp_is_wrap_ws(u32 cp) {
    return cp == ' ' || cp == '\t' || cp == NOTE_CP_IDEO_SPACE;
}

static b32 note_cp_is_break_after_punct(u32 cp) {
    switch (cp) {
    case '-':
    case '/':
    case '\\':
    case ',':
    case ';':
    case ':':
    case '|':
        return 1;
    default:
        return 0;
    }
}

static b32 note_cp_is_ascii_no_start(u32 cp) {
    switch (cp) {
    case '.':
    case ',':
    case ';':
    case ':':
    case '!':
    case '?':
    case ')':
    case ']':
    case '}':
        return 1;
    default:
        return 0;
    }
}

i32 note_space_adv_26_6(const OS_FontPage *pg, OS_FontStyle style, i32 font_px) {
    if (pg && pg->ascii_adv_26_6[0] > 0) return (i32)pg->ascii_adv_26_6[0];
    OS_Glyph g = os_font_glyph(style, font_px, (u32)ASCII_SPACE);
    if (g.adv_26_6 > 0) return g.adv_26_6;
    if (g.advance > 0) return (i32)i64_min((i64)g.advance << OS_FONT_ADV_SHIFT, (i64)I32_MAX);
    i64 fb = (i64)i32_max(1, font_px / NOTE_SPACE_FALLBACK_DV) << OS_FONT_ADV_SHIFT;
    return (i32)i64_min(fb, (i64)I32_MAX);
}

static i64 note_tab_advance_26_6_i64(i64 cur_x_26_6, i32 space_adv_26_6, i32 tab_width) {
    i64 sw = (i64)i32_max(OS_FONT_ADV_UNIT, space_adv_26_6);
    i64 tw = (i64)i32_clamp(NOTE_TAB_MIN, tab_width, NOTE_TAB_MAX);
    i64 tab_w = sw * tw;
    i64 cx = cur_x_26_6 < 0 ? 0 : cur_x_26_6;
    i64 rem = (tab_w > 0) ? (cx % tab_w) : 0;
    i64 adv = tab_w - rem;
    return adv < sw ? sw : adv;
}

i32 note_tab_advance_26_6(i32 cur_x_26_6, i32 space_adv_26_6, i32 tab_width) {
    i64 adv = note_tab_advance_26_6_i64((i64)cur_x_26_6, space_adv_26_6, tab_width);
    return (i32)i64_min(adv, (i64)I32_MAX);
}

i32 note_tab_advance_px(i32 cur_x, i32 space_w, i32 tab_width) {
    i64 sw = (i64)i32_max(1, space_w);
    i64 tw = (i64)i32_clamp(NOTE_TAB_MIN, tab_width, NOTE_TAB_MAX);
    i64 tab_w = sw * tw;
    i64 cx = cur_x < 0 ? 0 : (i64)cur_x;
    i64 rem = (tab_w > 0) ? (cx % tab_w) : 0;
    i64 adv = tab_w - rem;
    if (adv < sw) adv = sw;
    return (i32)i64_min(adv, (i64)I32_MAX);
}

static void note_decode_display_cp(const u8 *data, isize len, isize pos,
                                   u32 *out_cp, isize *out_step) {
    if (!data || pos < 0 || pos >= len) {
        if (out_cp) *out_cp = 0;
        if (out_step) *out_step = 0;
        return;
    }
    u8 b0 = data[pos];
    if ((b0 < NOTE_ASCII_CTRL_LIMIT && b0 != '\t') || b0 == NOTE_ASCII_DEL) {
        if (out_cp) *out_cp = NOTE_CP_MID_DOT;
        if (out_step) *out_step = 1;
        return;
    }
    if (b0 < UTF8_ASCII_LIMIT) {
        if (out_cp) *out_cp = (u32)b0;
        if (out_step) *out_step = 1;
        return;
    }
    isize rem = len - pos;
    if (b0 >= NOTE_UTF8_2B_MIN && b0 <= NOTE_UTF8_2B_MAX && rem >= UTF8_LEN_2) {
        u8 b1 = data[pos + 1];
        if ((b1 & UTF8_CONT_MASK) == UTF8_CONT_TAG) {
            if (out_cp) {
                *out_cp = ((u32)(b0 & UTF8_LEAD2_VAL) << UTF8_SHIFT_1) | (u32)(b1 & UTF8_CONT_VAL);
            }
            if (out_step) *out_step = UTF8_LEN_2;
            return;
        }
    } else if (b0 >= NOTE_UTF8_3B_MIN && b0 <= NOTE_UTF8_3B_MAX && rem >= UTF8_LEN_3) {
        u8 b1 = data[pos + 1];
        u8 b2 = data[pos + UTF8_LEN_2];
        if ((b1 & UTF8_CONT_MASK) == UTF8_CONT_TAG &&
            (b2 & UTF8_CONT_MASK) == UTF8_CONT_TAG &&
            !(b0 == NOTE_UTF8_3B_MIN && b1 < NOTE_UTF8_3B_E0_MIN) &&
            !(b0 == NOTE_UTF8_3B_SURR && b1 >= NOTE_UTF8_3B_E0_MIN)) {
            if (out_cp) {
                *out_cp = ((u32)(b0 & UTF8_LEAD3_VAL) << UTF8_SHIFT_2) |
                          ((u32)(b1 & UTF8_CONT_VAL) << UTF8_SHIFT_1) | (u32)(b2 & UTF8_CONT_VAL);
            }
            if (out_step) *out_step = UTF8_LEN_3;
            return;
        }
    } else if (b0 >= NOTE_UTF8_4B_MIN && b0 <= NOTE_UTF8_4B_MAX && rem >= UTF8_LEN_4) {
        u8 b1 = data[pos + 1];
        u8 b2 = data[pos + UTF8_LEN_2];
        u8 b3 = data[pos + NOTE_UTF8_BYTE3_OFF];
        if ((b1 & UTF8_CONT_MASK) == UTF8_CONT_TAG &&
            (b2 & UTF8_CONT_MASK) == UTF8_CONT_TAG &&
            (b3 & UTF8_CONT_MASK) == UTF8_CONT_TAG &&
            !(b0 == NOTE_UTF8_4B_MIN && b1 < NOTE_UTF8_4B_F0_MIN) &&
            !(b0 == NOTE_UTF8_4B_MAX && b1 >= NOTE_UTF8_4B_F0_MIN)) {
            if (out_cp) {
                *out_cp = ((u32)(b0 & UTF8_LEAD4_VAL) << UTF8_SHIFT_3) |
                          ((u32)(b1 & UTF8_CONT_VAL) << UTF8_SHIFT_2) |
                          ((u32)(b2 & UTF8_CONT_VAL) << UTF8_SHIFT_1) | (u32)(b3 & UTF8_CONT_VAL);
            }
            if (out_step) *out_step = UTF8_LEN_4;
            return;
        }
    }
    if (out_cp) *out_cp = UTF8_REPLACEMENT;
    if (out_step) *out_step = 1;
}

static i64 note_cp_advance_26_6(const OS_FontPage *pg, OS_FontStyle style, i32 font_px,
                                u32 cp, u32 *io_prev_cp, i64 cur_x_26_6,
                                i32 space_adv_26_6, i32 tab_width) {
    u32 prev_cp = io_prev_cp ? *io_prev_cp : 0u;
    if (cp == '\t') {
        if (io_prev_cp) *io_prev_cp = 0u;
        return note_tab_advance_26_6_i64(cur_x_26_6, space_adv_26_6, tab_width);
    }
    if (cp == '\r' || cp == '\n') {
        if (io_prev_cp) *io_prev_cp = 0u;
        return 0;
    }
    i64 kern = 0;
    if (prev_cp != 0u) {
        if (pg && prev_cp >= (u32)ASCII_SPACE && prev_cp <= (u32)NOTE_ASCII_PRINT_MAX &&
            cp >= (u32)ASCII_SPACE && cp <= (u32)NOTE_ASCII_PRINT_MAX) {
            kern = (i64)pg->ascii_kern_26_6[prev_cp - (u32)ASCII_SPACE][cp - (u32)ASCII_SPACE];
        } else {
            kern = (i64)os_font_kerning_26_6(style, font_px, prev_cp, cp);
        }
    }
    i64 adv = 0;
    if (pg && cp >= (u32)ASCII_SPACE && cp <= (u32)NOTE_ASCII_PRINT_MAX) {
        u32 idx = cp - (u32)ASCII_SPACE;
        adv = (pg->ascii_adv_26_6[idx] > 0)
                  ? (i64)pg->ascii_adv_26_6[idx]
                  : ((pg->ascii_adv[idx] > 0) ? ((i64)pg->ascii_adv[idx] << OS_FONT_ADV_SHIFT) : 0);
    } else {
        OS_Glyph g = os_font_glyph(style, font_px, cp);
        adv = (g.adv_26_6 > 0) ? (i64)g.adv_26_6
                               : ((g.advance > 0) ? ((i64)g.advance << OS_FONT_ADV_SHIFT) : 0);
    }
    if (io_prev_cp) *io_prev_cp = cp;
    return kern + (adv > 0 ? adv : 0);
}

static i64 note_measure_span_26_6_i64(Str line, isize start_byte, isize end_byte, i64 start_x_26_6,
                                      OS_FontStyle style, i32 font_px, i32 tab_width) {
    if (!line.data || line.len <= 0) return 0;
    start_byte = isize_clamp(0, start_byte, line.len);
    end_byte = isize_clamp(start_byte, end_byte, line.len);
    if (start_byte >= end_byte) return 0;

    const OS_FontPage *pg = os_font_page(style, font_px);
    i32 space_adv = note_space_adv_26_6(pg, style, font_px);
    i64 sx = start_x_26_6 < 0 ? 0 : start_x_26_6;
    i64 cur_x = sx;
    u32 prev_cp = 0u;
    isize pos = start_byte;

    while (pos < end_byte) {
        u8 b0 = line.data[pos];
        if (pg && b0 >= (u8)ASCII_SPACE && b0 <= (u8)NOTE_ASCII_PRINT_MAX) {
            u32 cp = (u32)b0;
            u32 idx = cp - (u32)ASCII_SPACE;
            if (prev_cp >= (u32)ASCII_SPACE && prev_cp <= (u32)NOTE_ASCII_PRINT_MAX) {
                cur_x += (i64)pg->ascii_kern_26_6[prev_cp - (u32)ASCII_SPACE][idx];
            } else if (prev_cp != 0u) {
                cur_x += (i64)os_font_kerning_26_6(style, font_px, prev_cp, cp);
            }
            i64 adv = (pg->ascii_adv_26_6[idx] > 0)
                          ? (i64)pg->ascii_adv_26_6[idx]
                          : ((pg->ascii_adv[idx] > 0) ? ((i64)pg->ascii_adv[idx] << OS_FONT_ADV_SHIFT) : 0);
            if (adv > 0) cur_x += adv;
            prev_cp = cp;
            pos++;
        } else {
            u32 cp = 0;
            isize step = 1;
            note_decode_display_cp(line.data, end_byte, pos, &cp, &step);
            if (step <= 0) step = 1;
            if (b0 < NOTE_ASCII_CTRL_LIMIT || b0 == NOTE_ASCII_DEL) prev_cp = 0u;
            cur_x += note_cp_advance_26_6(pg, style, font_px, cp, &prev_cp, cur_x, space_adv, tab_width);
            if (b0 < NOTE_ASCII_CTRL_LIMIT || b0 == NOTE_ASCII_DEL) prev_cp = 0u;
            pos += step;
        }
    }
    return cur_x - sx;
}

i32 note_measure_span_26_6(Str line, isize start_byte, isize end_byte, i32 start_x_26_6,
                           OS_FontStyle style, i32 font_px, i32 tab_width) {
    i64 sx = start_x_26_6 < 0 ? 0 : (i64)start_x_26_6;
    i64 res = note_measure_span_26_6_i64(line, start_byte, end_byte, sx, style, font_px, tab_width);
    return (i32)i64_clamp(0, res, (i64)I32_MAX);
}

i32 note_measure_span_px(Str line, isize start_byte, isize end_byte, i32 start_x,
                         OS_FontStyle style, i32 font_px, i32 tab_width) {
    i64 sx = start_x < 0 ? 0 : ((i64)start_x << OS_FONT_ADV_SHIFT);
    i64 span_26_6 = note_measure_span_26_6_i64(line, start_byte, end_byte, sx,
                                               style, font_px, tab_width);
    if (span_26_6 <= 0) return 0;
    return (i32)i64_min((span_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT, (i64)I32_MAX);
}

isize note_byte_from_x_px(Str line, isize seg_start, isize seg_end, i32 target_x,
                          OS_FontStyle style, i32 font_px, i32 tab_width) {
    if (!line.data || line.len <= 0) return 0;
    seg_start = isize_clamp(0, seg_start, line.len);
    seg_end = isize_clamp(seg_start, seg_end, line.len);
    if (seg_start >= seg_end || target_x <= 0) return seg_start;

    const OS_FontPage *pg = os_font_page(style, font_px);
    i32 space_adv = note_space_adv_26_6(pg, style, font_px);
    i64 target_26_6 = (i64)target_x << OS_FONT_ADV_SHIFT;
    i64 cur_x = 0;
    u32 prev_cp = 0u;
    isize pos = seg_start;

    while (pos < seg_end) {
        u8 b0 = line.data[pos];
        if (pg && b0 >= (u8)ASCII_SPACE && b0 <= (u8)NOTE_ASCII_PRINT_MAX) {
            u32 cp = (u32)b0;
            u32 idx = cp - (u32)ASCII_SPACE;
            i64 kern = (prev_cp >= (u32)ASCII_SPACE && prev_cp <= (u32)NOTE_ASCII_PRINT_MAX)
                           ? (i64)pg->ascii_kern_26_6[prev_cp - (u32)ASCII_SPACE][idx]
                           : (prev_cp != 0u ? (i64)os_font_kerning_26_6(style, font_px, prev_cp, cp) : 0);
            i64 adv = (pg->ascii_adv_26_6[idx] > 0)
                          ? (i64)pg->ascii_adv_26_6[idx]
                          : ((pg->ascii_adv[idx] > 0) ? ((i64)pg->ascii_adv[idx] << OS_FONT_ADV_SHIFT) : 0);
            adv = kern + (adv > 0 ? adv : 0);
            prev_cp = cp;
            if (adv > 0 && target_26_6 < cur_x + adv) {
                return ((target_26_6 - cur_x) * (i64)NOTE_MID_SCALE < adv) ? pos : (pos + 1);
            }
            cur_x += adv;
            pos++;
        } else {
            u32 cp = 0;
            isize step = 1;
            note_decode_display_cp(line.data, seg_end, pos, &cp, &step);
            if (step <= 0) step = 1;
            if (b0 < NOTE_ASCII_CTRL_LIMIT || b0 == NOTE_ASCII_DEL) prev_cp = 0u;
            i64 adv = note_cp_advance_26_6(pg, style, font_px, cp, &prev_cp, cur_x, space_adv, tab_width);
            if (b0 < NOTE_ASCII_CTRL_LIMIT || b0 == NOTE_ASCII_DEL) prev_cp = 0u;
            if (adv > 0 && target_26_6 < cur_x + adv) {
                if ((target_26_6 - cur_x) * (i64)NOTE_MID_SCALE < adv) {
                    return pos;
                }
                return pos + step;
            }
            cur_x += adv;
            pos += step;
        }
    }
    return seg_end;
}

static b32 note_can_break_between(u32 prev_cp, u32 cp) {
    if (note_cp_is_wrap_ws(prev_cp) || note_cp_is_wrap_ws(cp)) return 0;
    b32 prev_cjk = note_cp_is_cjk(prev_cp);
    b32 cur_cjk = note_cp_is_cjk(cp);
    if (!prev_cjk && !cur_cjk) return 0;
    if (note_cp_is_cjk_no_start(cp) || note_cp_is_cjk_no_end(prev_cp)) return 0;
    if (prev_cjk && !cur_cjk && note_cp_is_ascii_no_start(cp)) return 0;
    return 1;
}

i32 note_wrap_line(Str line, OS_FontStyle style, i32 font_px, i32 tab_width,
                   i32 max_w_px, NoteWrapSeg *out_segs, i32 max_segs) {
    if (!out_segs || max_segs <= 0) return 0;
    if (!line.data || line.len <= 0) {
        out_segs[0].start = 0;
        out_segs[0].end = 0;
        out_segs[0].width_px = 0;
        return 1;
    }
    if (line.len > (isize)I32_MAX) line.len = (isize)I32_MAX;
    if (max_w_px <= 0 || max_segs == 1) {
        out_segs[0].start = 0;
        out_segs[0].end = (i32)line.len;
        out_segs[0].width_px = note_measure_span_px(line, 0, line.len, 0, style, font_px, tab_width);
        return 1;
    }

    const OS_FontPage *pg = os_font_page(style, font_px);
    i32 space_adv = note_space_adv_26_6(pg, style, font_px);
    i64 max_w_26_6 = (i64)max_w_px << OS_FONT_ADV_SHIFT;

    i32 seg_count = 0;
    isize seg_start = 0;

    while (seg_start < line.len && seg_count < max_segs) {
        if (seg_count == max_segs - 1) {
            i32 rem_w = note_measure_span_px(line, seg_start, line.len, 0, style, font_px, tab_width);
            out_segs[seg_count].start = (i32)seg_start;
            out_segs[seg_count].end = (i32)line.len;
            out_segs[seg_count].width_px = rem_w;
            seg_count++;
            break;
        }

        isize pos = seg_start;
        i64 cur_x = 0;
        isize last_break_byte = seg_start;
        i64 last_break_w = 0;
        u32 prev_cp = 0;
        u32 kern_prev = 0;
        b32 has_prev = 0;
        b32 wrapped = 0;

        while (pos < line.len) {
            isize cp_byte = pos;
            u8 b0 = line.data[pos];
            if (pg && b0 >= (u8)ASCII_SPACE && b0 <= (u8)NOTE_ASCII_PRINT_MAX &&
                prev_cp < UTF8_ASCII_LIMIT) {
                u32 cp = (u32)b0;
                u32 idx = cp - (u32)ASCII_SPACE;
                i64 kern = (kern_prev >= (u32)ASCII_SPACE && kern_prev <= (u32)NOTE_ASCII_PRINT_MAX)
                               ? (i64)pg->ascii_kern_26_6[kern_prev - (u32)ASCII_SPACE][idx]
                               : 0;
                i64 adv = (pg->ascii_adv_26_6[idx] > 0)
                              ? (i64)pg->ascii_adv_26_6[idx]
                              : ((pg->ascii_adv[idx] > 0) ? ((i64)pg->ascii_adv[idx] << OS_FONT_ADV_SHIFT) : 0);
                adv = kern + (adv > 0 ? adv : 0);
                kern_prev = cp;
                if (cp_byte > seg_start && adv > 0 && cur_x + adv > max_w_26_6) {
                    isize break_byte = (last_break_byte > seg_start) ? last_break_byte : cp_byte;
                    i64 break_w = (last_break_byte > seg_start) ? last_break_w : cur_x;
                    out_segs[seg_count].start = (i32)seg_start;
                    out_segs[seg_count].end = (i32)break_byte;
                    out_segs[seg_count].width_px = (i32)i64_clamp(0, (break_w + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT, (i64)I32_MAX);
                    seg_count++;
                    seg_start = break_byte;
                    wrapped = 1;
                    break;
                }
                cur_x += adv;
                if (b0 == ' ' || note_cp_is_break_after_punct(cp)) {
                    last_break_byte = pos + 1;
                    last_break_w = cur_x;
                }
                prev_cp = cp;
                has_prev = 1;
                pos++;
                continue;
            }
            u32 cp = 0;
            isize step = 1;
            note_decode_display_cp(line.data, line.len, pos, &cp, &step);
            if (step <= 0) step = 1;
            isize next_byte = pos + step;
            if (b0 < NOTE_ASCII_CTRL_LIMIT || b0 == NOTE_ASCII_DEL) kern_prev = 0u;
            i64 adv = note_cp_advance_26_6(pg, style, font_px, cp, &kern_prev, cur_x, space_adv, tab_width);
            if (b0 < NOTE_ASCII_CTRL_LIMIT || b0 == NOTE_ASCII_DEL) kern_prev = 0u;

            if (has_prev && note_can_break_between(prev_cp, cp)) {
                last_break_byte = cp_byte;
                last_break_w = cur_x;
            }

            if (cp_byte > seg_start && adv > 0 && cur_x + adv > max_w_26_6) {
                isize break_byte = (last_break_byte > seg_start) ? last_break_byte : cp_byte;
                i64 break_w = (last_break_byte > seg_start) ? last_break_w : cur_x;
                out_segs[seg_count].start = (i32)seg_start;
                out_segs[seg_count].end = (i32)break_byte;
                out_segs[seg_count].width_px = (i32)i64_clamp(0, (break_w + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT, (i64)I32_MAX);
                seg_count++;
                seg_start = break_byte;
                wrapped = 1;
                break;
            }

            cur_x += adv;

            if (note_cp_is_wrap_ws(cp) || note_cp_is_break_after_punct(cp)) {
                last_break_byte = next_byte;
                last_break_w = cur_x;
            }

            prev_cp = cp;
            has_prev = 1;
            pos = next_byte;
        }

        if (!wrapped) {
            out_segs[seg_count].start = (i32)seg_start;
            out_segs[seg_count].end = (i32)line.len;
            out_segs[seg_count].width_px = (i32)i64_clamp(0, (cur_x + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT, (i64)I32_MAX);
            seg_count++;
            seg_start = line.len;
        }
    }

    return seg_count;
}
