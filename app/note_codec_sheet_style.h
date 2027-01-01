#pragma once

/*
 * app/note_codec_sheet_style.h — ODS & XLSX Cell Style Import & Round-Trip Export (Pure C11).
 *
 * Implements:
 *  - ODS style parser for styles.xml + content.xml (<office:styles> & <office:automatic-styles>)
 *    with bounded parent-style inheritance resolution (depth <= 8)
 *  - XLSX theme1.xml + styles.xml parser (fonts, solid fills, borders, cellXfs, alignment,
 *    64-entry OOXML legacy indexed palette, and HSL luminance tinting)
 *  - ODS <office:automatic-styles>, <table:table-column>, and table:style-name emitters
 *  - XLSX xl/styles.xml and <cols> emitters with cross-sheet style deduplication
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_xml.h"
#include "app/note_sheet_style.h"

enum {
    SHS_ODS_FAM_NONE = 0,         SHS_ODS_FAM_CELL = 1,         SHS_ODS_FAM_COL = 2,
    SHS_ODS_FAM_ROW = 3,          SHS_ODS_INIT_CAP = 64,        SHS_ODS_MAX_STYLES = 4096,
    SHS_ODS_INHERIT_MAX = 8,      SHS_BOLD_WEIGHT_MIN = 600,    SHS_MAX_EMPTY_STYLED_REP = 64,
    SHS_EXP_BG = 1u << 0,         SHS_EXP_FG = 1u << 1,         SHS_EXP_BOLD = 1u << 2,
    SHS_EXP_ITALIC = 1u << 3,     SHS_EXP_UNDER = 1u << 4,      SHS_EXP_STRIKE = 1u << 5,
    SHS_EXP_BT = 1u << 6,         SHS_EXP_BB = 1u << 7,         SHS_EXP_BL = 1u << 8,
    SHS_EXP_BR = 1u << 9,         SHS_EXP_ALIGN = 1u << 10,     SHS_INHERIT_FLAG_CNT = 8,
    SHS_XLSX_THEME_COUNT = 12,    SHS_XLSX_INDEXED_COUNT = 64,  SHS_XLSX_MAX_PARTS = 2048,
    SHS_XLSX_MAX_XFS = 4096,      SHS_XLSX_SEC_NONE = 0,        SHS_XLSX_SEC_FONTS = 1,
    SHS_XLSX_SEC_FILLS = 2,       SHS_XLSX_SEC_BORDERS = 3,     SHS_XLSX_SEC_CELLXFS = 4,
    SHS_XLSX_SEC_SKIP = 5,        SHS_XLSX_BUILTIN_FILLS = 2,   SHS_HEX_BUF_CAP = 12,
    SHS_FMT_TMP_CAP = 256,        SHS_RGB_MAX = 255,            SHS_RGB_MASK = 0xFFFFFFu,
    SHS_NIBBLE_SHIFT = 4,         SHS_NIBBLE_MASK = 0xFu,       SHS_HEX_SHIFT_TOP = 20,
    SHS_SYS_BLACK_RGB = 0x000000u, SHS_SYS_WHITE_RGB = 0xFFFFFFu, SHS_GROW_MUL = 2,
    SHS_FONT_STYLE_FLAGS = NCELL_F_HAS_FG | NCELL_F_BOLD | NCELL_F_ITALIC | NCELL_F_UNDERLINE | NCELL_F_STRIKE,
    SHS_VIS_EMPTY_FLAGS = NCELL_F_HAS_BG | NCELL_F_BORDER_ALL,
};

static const f64 SHS_RGB_MAX_F = 255.0, SHS_HSL_TWO = 2.0, SHS_HSL_FOUR = 4.0, SHS_HSL_SIX = 6.0;
static const f64 SHS_HSL_THIRD = 1.0 / 3.0, SHS_HSL_TWO_THIRDS = 2.0 / 3.0, SHS_HSL_SIXTH = 1.0 / 6.0;
static const f64 SHS_XLSX_COL_W_MUL = 7.5, SHS_XLSX_COL_W_ADD = 12.0, SHS_XLSX_COL_W_MIN = 4.0;
static const f64 SHS_ODS_PX_TO_PT = 0.75, SHS_TINT_EPS = 1e-6;
static const char kShsHexDigits[] = "0123456789ABCDEF";

static const char *const kShsThemeTags[SHS_XLSX_THEME_COUNT] = {
    "lt1", "dk1", "lt2", "dk2", "accent1", "accent2",
    "accent3", "accent4", "accent5", "accent6", "hlink", "folHlink",
};

static const u32 kShsDefaultThemeRgb[SHS_XLSX_THEME_COUNT] = {
    0xFFFFFFu, 0x000000u, 0xE7E6E6u, 0x44546Au, 0x4472C4u, 0xED7D31u,
    0xA5A5A5u, 0xFFC000u, 0x5B9BD5u, 0x70AD47u, 0x0563C1u, 0x954F72u,
};

static const u32 kShsXlsxIndexedRgb[SHS_XLSX_INDEXED_COUNT] = {
    0x000000u, 0xFFFFFFu, 0xFF0000u, 0x00FF00u, 0x0000FFu, 0xFFFF00u, 0xFF00FFu, 0x00FFFFu,
    0x000000u, 0xFFFFFFu, 0xFF0000u, 0x00FF00u, 0x0000FFu, 0xFFFF00u, 0xFF00FFu, 0x00FFFFu,
    0x800000u, 0x008000u, 0x000080u, 0x808000u, 0x800080u, 0x008080u, 0xC0C0C0u, 0x808080u,
    0x9999FFu, 0x993366u, 0xFFFFCCu, 0xCCFFFFu, 0x660066u, 0xFF8080u, 0x0066CCu, 0xCCCCFFu,
    0x000080u, 0xFF00FFu, 0xFFFF00u, 0x00FFFFu, 0x800080u, 0x800000u, 0x008080u, 0x0000FFu,
    0x00CCFFu, 0xCCFFFFu, 0xCCFFCCu, 0xFFFF99u, 0x99CCFFu, 0xFF99CCu, 0xCC99FFu, 0xFFCC99u,
    0x3366FFu, 0x33CCCCu, 0x99CC00u, 0xFFCC00u, 0xFF9900u, 0xFF6600u, 0x666699u, 0x969696u,
    0x003366u, 0x339966u, 0x003300u, 0x333300u, 0x993300u, 0x993366u, 0x333399u, 0x333333u,
};

static const u16 kShsOdsInheritBits[SHS_INHERIT_FLAG_CNT][2] = {
    { SHS_EXP_BOLD, NCELL_F_BOLD },       { SHS_EXP_ITALIC, NCELL_F_ITALIC },
    { SHS_EXP_UNDER, NCELL_F_UNDERLINE }, { SHS_EXP_STRIKE, NCELL_F_STRIKE },
    { SHS_EXP_BT, NCELL_F_BORDER_T },     { SHS_EXP_BB, NCELL_F_BORDER_B },
    { SHS_EXP_BL, NCELL_F_BORDER_L },     { SHS_EXP_BR, NCELL_F_BORDER_R },
};

typedef struct { Str name; Str parent; NoteCellStyle style; u16 explicit_mask; u8 family; u8 pad; i32 col_width_px; } OdsStyleDef;
typedef struct { OdsStyleDef *items; i32 count; i32 cap; } OdsStyleTable;
typedef struct { u32 rgb; u16 flags; u16 pad; } XlsxStylePart;
typedef struct { NoteCellStyle *xfs; i32 xf_count; i32 xf_cap; } XlsxStyleTable;
typedef struct { u16 *sheet_xf[NOTE_SHEET_MAX_COUNT]; i32 sheet_cap[NOTE_SHEET_MAX_COUNT]; i32 xf_count; b32 has_styles; } XlsxExportStyleMap;
typedef struct { NoteCellStyle style; i32 font_id; i32 fill_id; i32 border_id; } XlsxExportXfRec;

/* ---- Shared Style & XML Helpers ---- */

static inline b32 shs_next_attr(XmlReader *r, XmlTok *out) {
    if (r->state != XML_ST_ATTRS) return 0;
    xml_skip_ws(r);
    if (r->pos >= r->len || r->src[r->pos] == '>' || r->src[r->pos] == '/') return 0;
    return xml_next(r, out) && out->kind == XML_ATTR;
}

static b32 shs_xbuf_fmt(XmlBuf *b, const char *fmt, ...) BASE_PRINTF(2, 3);
static b32 shs_xbuf_fmt(XmlBuf *b, const char *fmt, ...) {
    char tmp[SHS_FMT_TMP_CAP];
    va_list ap;
    va_start(ap, fmt);
    StrBuf sb = sb_from_buf(tmp, (isize)sizeof(tmp));
    sb_vfmt(&sb, fmt, ap);
    va_end(ap);
    return xml_buf_append_raw(b, str_make(tmp, sb.len));
}

static b32 shs_dyn_grow(void **ptr, i32 *cap, i32 count, i32 max_n, usize elem_sz) {
    if (count >= max_n) return 0;
    if (count < *cap) return 1;
    i32 ncap = (*cap > 0) ? (*cap * SHS_GROW_MUL) : SHS_ODS_INIT_CAP;
    if (ncap > max_n) ncap = max_n;
    void *np = os_mem_realloc(*ptr, (usize)ncap * elem_sz);
    if (!np) return 0;
    *ptr = np;
    *cap = ncap;
    return 1;
}

static b32 shs_append_hex_rgb(XmlBuf *b, u32 rgb, b32 with_hash, b32 with_ff) {
    char buf[SHS_HEX_BUF_CAP];
    isize n = 0;
    if (with_hash) buf[n++] = '#';
    if (with_ff) {
        buf[n++] = 'F';
        buf[n++] = 'F';
    }
    for (i32 sh = SHS_HEX_SHIFT_TOP; sh >= 0; sh -= SHS_NIBBLE_SHIFT) {
        buf[n++] = kShsHexDigits[(rgb >> sh) & (u32)SHS_NIBBLE_MASK];
    }
    return xml_buf_append_raw(b, str_make(buf, n));
}

static inline b32 shs_style_is_visible_empty(const NoteCellStyle *s) {
    return (s && (s->flags & (u16)SHS_VIS_EMPTY_FLAGS) != 0u) ? 1 : 0;
}

static inline b32 shs_sheet_styles_has_any(const NoteSheetStyles *st) {
    if (!st) return 0;
    if (st->cell_count > 0 || st->row_count > 0 || st->palette_count > 1) return 1;
    for (i32 c = 0; c < NOTE_TBL_MAX_COLS; ++c) {
        if (!sheet_style_h_is_nil(st->col_default[c]) || st->col_width_px[c] > 0) return 1;
    }
    return 0;
}

static inline void shs_attach_sheet_styles(NoteSheetBook **sheets, NoteSheetStyles *sh_st) {
    if (!sh_st) return;
    if (sheets && *sheets && (*sheets)->count > 0 && shs_sheet_styles_has_any(sh_st)) {
        NoteSheetEntry *se = &(*sheets)->sheets[(*sheets)->count - 1];
        se->styles = sh_st;
        se->free_styles = note_sheet_styles_free_void;
        return;
    }
    note_sheet_styles_free(sh_st);
}

static inline u16 shs_get_explicit_cell_id(const NoteSheetStyles *st, i64 row, i32 col) {
    if (!st || !st->cells || st->cell_cap <= 0 || row < 0 || row > (i64)I32_MAX || col < 0 || col >= NOTE_TBL_MAX_COLS) return 0u;
    u32 mask = (u32)(st->cell_cap - 1), idx = (u32)nsh_hash_rc((i32)row, col) & mask;
    for (i32 p = 0; p < st->cell_cap && st->cells[idx].state != NSH_SLOT_EMPTY; ++p) {
        if (st->cells[idx].state == NSH_SLOT_USED && st->cells[idx].row == (u32)row && (i32)st->cells[idx].col == col) {
            return sheet_style_h_raw(st->cells[idx].style_h);
        }
        idx = (idx + 1u) & mask;
    }
    return 0u;
}

static inline u16 shs_get_row_id(const NoteSheetStyles *st, i64 row) {
    if (!st || !st->rows || st->row_cap <= 0 || row < 0 || row > (i64)I32_MAX) return 0u;
    u32 mask = (u32)(st->row_cap - 1), idx = (u32)nsh_hash_rc((i32)row, 0) & mask;
    for (i32 p = 0; p < st->row_cap && st->rows[idx].used; ++p) {
        if (st->rows[idx].row == (i32)row) return sheet_style_h_raw(st->rows[idx].style_h);
        idx = (idx + 1u) & mask;
    }
    return 0u;
}

static inline i32 shs_row_max_styled_col(const NoteSheetStyles *st, i64 row, i32 cur_cols) {
    if (!st || st->cell_count <= 0 || st->max_styled_col < cur_cols) return cur_cols;
    for (i32 c = i32_min(NOTE_TBL_MAX_COLS - 1, st->max_styled_col); c >= cur_cols; --c) {
        if (shs_get_explicit_cell_id(st, row, c) > 0u) return c + 1;
    }
    return cur_cols;
}

static inline const char *shs_align_str(u8 align, b32 is_ods) {
    if (align == (u8)NCELL_ALIGN_CENTER) return "center";
    if (align == (u8)NCELL_ALIGN_RIGHT) return is_ods ? "end" : "right";
    return is_ods ? "start" : "left";
}

/* ---- ODS Style Map Parser ---- */

static inline void ods_style_table_free(OdsStyleTable *tbl) {
    if (!tbl) return;
    os_mem_free(tbl->items);
    mem_zero(tbl, sizeof(*tbl));
}

static i32 ods_style_find_idx(const OdsStyleTable *tbl, Str name, u8 family) {
    if (!tbl || name.len <= 0) return IDX_NONE;
    for (i32 i = 0; i < tbl->count; ++i) {
        if (tbl->items[i].family == family && str_eq(tbl->items[i].name, name)) return i;
    }
    return IDX_NONE;
}

static OdsStyleDef *ods_style_upsert(OdsStyleTable *tbl, Str name, u8 family) {
    i32 idx = ods_style_find_idx(tbl, name, family);
    if (idx >= 0) return &tbl->items[idx];
    if (!shs_dyn_grow((void **)&tbl->items, &tbl->cap, tbl->count, SHS_ODS_MAX_STYLES, sizeof(OdsStyleDef))) return 0;
    OdsStyleDef *def = &tbl->items[tbl->count++];
    mem_zero(def, sizeof(*def));
    def->name = name;
    def->family = family;
    return def;
}

static void shs_ods_set_flag(OdsStyleDef *cur, b32 on, u16 flag_bit, u16 exp_bit) {
    cur->explicit_mask |= exp_bit;
    if (on) cur->style.flags |= flag_bit;
    else cur->style.flags = (u16)(cur->style.flags & (u16)(~flag_bit));
}

static inline b32 shs_str_non_none(Str s) {
    Str t = str_trim(s);
    return (t.len > 0 && !str_eq_nocase(t, STR("none"))) ? 1 : 0;
}

static void shs_ods_parse_cell_props(XmlReader *xr, OdsStyleDef *cur) {
    XmlTok at;
    while (shs_next_attr(xr, &at)) {
        if (str_eq(at.name, STR("background-color"))) {
            Str v = str_trim(at.value);
            u32 rgb = 0u;
            b32 ok = !str_eq_nocase(v, STR("transparent")) && !str_eq_nocase(v, STR("none")) &&
                     note_sheet_parse_hex_rgb(v, &rgb);
            if (ok) cur->style.bg_rgb = rgb;
            shs_ods_set_flag(cur, ok, (u16)NCELL_F_HAS_BG, (u16)SHS_EXP_BG);
        } else if (str_eq(at.name, STR("border"))) {
            shs_ods_set_flag(cur, shs_str_non_none(at.value), (u16)NCELL_F_BORDER_ALL,
                             (u16)(SHS_EXP_BT | SHS_EXP_BB | SHS_EXP_BL | SHS_EXP_BR));
        } else if (str_eq(at.name, STR("border-top"))) shs_ods_set_flag(cur, shs_str_non_none(at.value), (u16)NCELL_F_BORDER_T, (u16)SHS_EXP_BT);
        else if (str_eq(at.name, STR("border-bottom"))) shs_ods_set_flag(cur, shs_str_non_none(at.value), (u16)NCELL_F_BORDER_B, (u16)SHS_EXP_BB);
        else if (str_eq(at.name, STR("border-left"))) shs_ods_set_flag(cur, shs_str_non_none(at.value), (u16)NCELL_F_BORDER_L, (u16)SHS_EXP_BL);
        else if (str_eq(at.name, STR("border-right"))) shs_ods_set_flag(cur, shs_str_non_none(at.value), (u16)NCELL_F_BORDER_R, (u16)SHS_EXP_BR);
    }
}

static void shs_ods_parse_text_props(XmlReader *xr, OdsStyleDef *cur) {
    XmlTok at;
    while (shs_next_attr(xr, &at)) {
        if (str_eq(at.name, STR("color"))) {
            u32 rgb = 0u;
            if (note_sheet_parse_hex_rgb(at.value, &rgb)) {
                cur->style.fg_rgb = rgb;
                shs_ods_set_flag(cur, 1, (u16)NCELL_F_HAS_FG, (u16)SHS_EXP_FG);
            }
        } else if (str_eq(at.name, STR("font-weight"))) {
            Str v = str_trim(at.value);
            i64 w = 0;
            b32 bold = str_eq_nocase(v, STR("bold")) || (str_parse_i64(v, &w) && w >= (i64)SHS_BOLD_WEIGHT_MIN);
            shs_ods_set_flag(cur, bold, (u16)NCELL_F_BOLD, (u16)SHS_EXP_BOLD);
        } else if (str_eq(at.name, STR("font-style"))) {
            Str v = str_trim(at.value);
            shs_ods_set_flag(cur, str_eq_nocase(v, STR("italic")) || str_eq_nocase(v, STR("oblique")),
                             (u16)NCELL_F_ITALIC, (u16)SHS_EXP_ITALIC);
        } else if (str_eq(at.name, STR("text-underline-style"))) {
            shs_ods_set_flag(cur, shs_str_non_none(at.value), (u16)NCELL_F_UNDERLINE, (u16)SHS_EXP_UNDER);
        } else if (str_eq(at.name, STR("text-line-through-style"))) {
            shs_ods_set_flag(cur, shs_str_non_none(at.value), (u16)NCELL_F_STRIKE, (u16)SHS_EXP_STRIKE);
        }
    }
}

static void shs_ods_parse_para_props(XmlReader *xr, OdsStyleDef *cur) {
    XmlTok at;
    while (shs_next_attr(xr, &at)) {
        if (!str_eq(at.name, STR("text-align"))) continue;
        Str v = str_trim(at.value);
        u8 al = (u8)NCELL_ALIGN_AUTO;
        if (str_eq_nocase(v, STR("start")) || str_eq_nocase(v, STR("left"))) al = (u8)NCELL_ALIGN_LEFT;
        else if (str_eq_nocase(v, STR("center"))) al = (u8)NCELL_ALIGN_CENTER;
        else if (str_eq_nocase(v, STR("end")) || str_eq_nocase(v, STR("right"))) al = (u8)NCELL_ALIGN_RIGHT;
        if (al != (u8)NCELL_ALIGN_AUTO) {
            cur->style.align = al;
            cur->explicit_mask |= (u16)SHS_EXP_ALIGN;
        }
    }
}

static void ods_parse_styles_xml(OdsStyleTable *tbl, Str xml, Arena *a) {
    if (!tbl || xml.len <= 0) return;
    XmlReader xr = xml_reader_from_str(xml);
    XmlTok tok, at;
    OdsStyleDef *cur = 0;
    while (xml_next(&xr, &tok)) {
        if (tok.kind == XML_OPEN_TAG || tok.kind == XML_SELF_CLOSE_TAG) {
            if (str_eq(tok.ns, STR("office")) && str_eq(tok.name, STR("body"))) break;
            if (str_eq(tok.ns, STR("style")) && str_eq(tok.name, STR("style"))) {
                Str sname = STR_EMPTY, sfam = STR_EMPTY, sparent = STR_EMPTY;
                while (shs_next_attr(&xr, &at)) {
                    if (str_eq(at.name, STR("name"))) sname = xml_unescape(a, at.value);
                    else if (str_eq(at.name, STR("family"))) sfam = at.value;
                    else if (str_eq(at.name, STR("parent-style-name"))) sparent = xml_unescape(a, at.value);
                }
                u8 fam = str_eq(sfam, STR("table-cell")) ? SHS_ODS_FAM_CELL
                       : (str_eq(sfam, STR("table-column")) ? SHS_ODS_FAM_COL
                       : (str_eq(sfam, STR("table-row")) ? SHS_ODS_FAM_ROW : SHS_ODS_FAM_NONE));
                OdsStyleDef *def = (fam != SHS_ODS_FAM_NONE && sname.len > 0) ? ods_style_upsert(tbl, sname, fam) : 0;
                if (def && sparent.len > 0) def->parent = sparent;
                cur = (tok.kind == XML_OPEN_TAG) ? def : 0;
            } else if (cur && str_eq(tok.ns, STR("style"))) {
                if (cur->family == SHS_ODS_FAM_CELL && str_eq(tok.name, STR("table-cell-properties"))) shs_ods_parse_cell_props(&xr, cur);
                else if (cur->family == SHS_ODS_FAM_CELL && str_eq(tok.name, STR("text-properties"))) shs_ods_parse_text_props(&xr, cur);
                else if (cur->family == SHS_ODS_FAM_CELL && str_eq(tok.name, STR("paragraph-properties"))) shs_ods_parse_para_props(&xr, cur);
                else if (cur->family == SHS_ODS_FAM_COL && str_eq(tok.name, STR("table-column-properties"))) {
                    while (shs_next_attr(&xr, &at)) {
                        if (str_eq(at.name, STR("column-width"))) {
                            i32 px = note_sheet_parse_css_len_px(at.value);
                            if (px > 0) cur->col_width_px = px;
                        }
                    }
                }
            }
        } else if (tok.kind == XML_CLOSE_TAG && str_eq(tok.ns, STR("style")) && str_eq(tok.name, STR("style"))) cur = 0;
    }
}

static void shs_ods_inherit_color(OdsStyleDef *dst, const OdsStyleDef *src, u16 exp_bit, u16 flag_bit, u32 *dst_rgb, u32 src_rgb) {
    if ((dst->explicit_mask & exp_bit) == 0u && (src->explicit_mask & exp_bit) != 0u) {
        *dst_rgb = src_rgb;
        shs_ods_set_flag(dst, (src->style.flags & flag_bit) != 0u, flag_bit, exp_bit);
    }
}

static void ods_resolve_style_parents(OdsStyleTable *tbl) {
    if (!tbl || tbl->count <= 0) return;
    for (i32 i = 0; i < tbl->count; ++i) {
        OdsStyleDef *dst = &tbl->items[i];
        if (dst->family != SHS_ODS_FAM_CELL || dst->parent.len <= 0) continue;
        Str pname = dst->parent;
        for (i32 depth = 0; depth < SHS_ODS_INHERIT_MAX && pname.len > 0; ++depth) {
            i32 pidx = ods_style_find_idx(tbl, pname, SHS_ODS_FAM_CELL);
            if (pidx < 0 || pidx == i) break;
            const OdsStyleDef *src = &tbl->items[pidx];
            shs_ods_inherit_color(dst, src, (u16)SHS_EXP_BG, (u16)NCELL_F_HAS_BG, &dst->style.bg_rgb, src->style.bg_rgb);
            shs_ods_inherit_color(dst, src, (u16)SHS_EXP_FG, (u16)NCELL_F_HAS_FG, &dst->style.fg_rgb, src->style.fg_rgb);
            for (i32 k = 0; k < SHS_INHERIT_FLAG_CNT; ++k) {
                u16 eb = kShsOdsInheritBits[k][0], fb = kShsOdsInheritBits[k][1];
                if ((dst->explicit_mask & eb) == 0u && (src->explicit_mask & eb) != 0u) {
                    shs_ods_set_flag(dst, (src->style.flags & fb) != 0u, fb, eb);
                }
            }
            if ((dst->explicit_mask & (u16)SHS_EXP_ALIGN) == 0u && (src->explicit_mask & (u16)SHS_EXP_ALIGN) != 0u) {
                dst->explicit_mask |= (u16)SHS_EXP_ALIGN;
                dst->style.align = src->style.align;
            }
            pname = src->parent;
        }
    }
}

static b32 ods_style_find_cell(const OdsStyleTable *tbl, Str name, NoteCellStyle *out_style) {
    if (out_style) mem_zero(out_style, sizeof(*out_style));
    i32 idx = ods_style_find_idx(tbl, name, SHS_ODS_FAM_CELL);
    if (idx < 0 || note_cell_style_is_empty(&tbl->items[idx].style)) return 0;
    if (out_style) *out_style = tbl->items[idx].style;
    return 1;
}

static i32 ods_style_find_col_w(const OdsStyleTable *tbl, Str name) {
    i32 idx = ods_style_find_idx(tbl, name, SHS_ODS_FAM_COL);
    return (idx >= 0) ? tbl->items[idx].col_width_px : 0;
}

/* ---- XLSX Theme & Style Parser ---- */

static inline void xlsx_style_table_free(XlsxStyleTable *tbl) {
    if (!tbl) return;
    os_mem_free(tbl->xfs);
    mem_zero(tbl, sizeof(*tbl));
}

static f64 shs_hue_to_rgb(f64 p, f64 q, f64 t) {
    if (t < 0.0) t += 1.0;
    if (t > 1.0) t -= 1.0;
    if (t < SHS_HSL_SIXTH) return p + (q - p) * SHS_HSL_SIX * t;
    if (t < 0.5) return q;
    if (t < SHS_HSL_TWO_THIRDS) return p + (q - p) * (SHS_HSL_TWO_THIRDS - t) * SHS_HSL_SIX;
    return p;
}

static u32 shs_apply_tint(u32 rgb, f64 tint) {
    if (f64_abs(tint) < SHS_TINT_EPS) return rgb & (u32)SHS_RGB_MASK;
    f64 r = (f64)((rgb >> 16) & (u32)BYTE_MASK) / SHS_RGB_MAX_F;
    f64 g = (f64)((rgb >> 8) & (u32)BYTE_MASK) / SHS_RGB_MAX_F;
    f64 b = (f64)(rgb & (u32)BYTE_MASK) / SHS_RGB_MAX_F;
    f64 mx = f64_max(r, f64_max(g, b)), mn = f64_min(r, f64_min(g, b)), l = (mx + mn) * 0.5, h = 0.0, s = 0.0;
    if (mx > mn) {
        f64 d = mx - mn;
        s = (l > 0.5) ? (d / (SHS_HSL_TWO - mx - mn)) : (d / (mx + mn));
        if (mx == r) h = (g - b) / d + ((g < b) ? SHS_HSL_SIX : 0.0);
        else if (mx == g) h = (b - r) / d + SHS_HSL_TWO;
        else h = (r - g) / d + SHS_HSL_FOUR;
        h /= SHS_HSL_SIX;
    }
    f64 nl = f64_clamp(0.0, (tint < 0.0) ? (l * (1.0 + tint)) : (l * (1.0 - tint) + tint), 1.0);
    f64 nr = nl, ng = nl, nb = nl;
    if (s > 0.0) {
        f64 q = (nl < 0.5) ? (nl * (1.0 + s)) : (nl + s - nl * s), p = SHS_HSL_TWO * nl - q;
        nr = shs_hue_to_rgb(p, q, h + SHS_HSL_THIRD);
        ng = shs_hue_to_rgb(p, q, h);
        nb = shs_hue_to_rgb(p, q, h - SHS_HSL_THIRD);
    }
    u32 ri = (u32)i32_clamp(0, (i32)(nr * SHS_RGB_MAX_F + 0.5), SHS_RGB_MAX);
    u32 gi = (u32)i32_clamp(0, (i32)(ng * SHS_RGB_MAX_F + 0.5), SHS_RGB_MAX);
    u32 bi = (u32)i32_clamp(0, (i32)(nb * SHS_RGB_MAX_F + 0.5), SHS_RGB_MAX);
    return (ri << 16) | (gi << 8) | bi;
}

static i32 shs_theme_slot_for_tag(Str name) {
    for (i32 i = 0; i < SHS_XLSX_THEME_COUNT; ++i) {
        if (str_eq_cstr(name, kShsThemeTags[i])) return i;
    }
    return IDX_NONE;
}

static void xlsx_parse_theme_xml(Str xml, u32 out_theme[SHS_XLSX_THEME_COUNT]) {
    mem_copy(out_theme, kShsDefaultThemeRgb, sizeof(kShsDefaultThemeRgb));
    if (xml.len <= 0) return;
    XmlReader xr = xml_reader_from_str(xml);
    XmlTok tok, at;
    b32 in_scheme = 0;
    i32 cur_slot = IDX_NONE;
    while (xml_next(&xr, &tok)) {
        if (tok.kind == XML_OPEN_TAG || tok.kind == XML_SELF_CLOSE_TAG) {
            if (str_eq(tok.name, STR("clrScheme"))) in_scheme = (tok.kind == XML_OPEN_TAG);
            else if (in_scheme && cur_slot == IDX_NONE) {
                i32 sl = shs_theme_slot_for_tag(tok.name);
                if (sl >= 0 && tok.kind == XML_OPEN_TAG) cur_slot = sl;
            } else if (in_scheme && cur_slot >= 0 && (str_eq(tok.name, STR("srgbClr")) || str_eq(tok.name, STR("sysClr")))) {
                Str val = STR_EMPTY, last_clr = STR_EMPTY;
                while (shs_next_attr(&xr, &at)) {
                    if (str_eq(at.name, STR("val"))) val = at.value;
                    else if (str_eq(at.name, STR("lastClr"))) last_clr = at.value;
                }
                u32 rgb = 0u;
                if (last_clr.len > 0 && note_sheet_parse_hex_rgb(last_clr, &rgb)) out_theme[cur_slot] = rgb;
                else if (val.len > 0 && note_sheet_parse_hex_rgb(val, &rgb)) out_theme[cur_slot] = rgb;
                else if (str_eq(val, STR("windowText"))) out_theme[cur_slot] = SHS_SYS_BLACK_RGB;
                else if (str_eq(val, STR("window"))) out_theme[cur_slot] = SHS_SYS_WHITE_RGB;
            }
        } else if (tok.kind == XML_CLOSE_TAG) {
            if (str_eq(tok.name, STR("clrScheme"))) break;
            if (in_scheme && cur_slot >= 0 && shs_theme_slot_for_tag(tok.name) == cur_slot) cur_slot = IDX_NONE;
        }
    }
}

static b32 shs_xlsx_attr_is_false(Str v) {
    Str t = str_trim(v);
    return str_eq(t, STR("0")) || str_eq_nocase(t, STR("false"));
}

static b32 shs_xlsx_parse_color_attrs(XmlReader *xr, const u32 theme_rgb[SHS_XLSX_THEME_COUNT], u32 *out_rgb) {
    XmlTok at;
    b32 has_color = 0, is_auto = 0;
    u32 rgb = 0u;
    f64 tint = 0.0;
    while (shs_next_attr(xr, &at)) {
        i64 idx = IDX_NONE;
        if (str_eq(at.name, STR("auto")) && !shs_xlsx_attr_is_false(at.value)) is_auto = 1;
        else if (str_eq(at.name, STR("rgb")) && note_sheet_parse_hex_rgb(at.value, &rgb)) has_color = 1;
        else if (str_eq(at.name, STR("theme")) && str_parse_i64(at.value, &idx) && idx >= 0 && idx < (i64)SHS_XLSX_THEME_COUNT) {
            rgb = theme_rgb[idx];
            has_color = 1;
        } else if (str_eq(at.name, STR("indexed")) && str_parse_i64(at.value, &idx) && idx >= 0 && idx < (i64)SHS_XLSX_INDEXED_COUNT) {
            rgb = kShsXlsxIndexedRgb[idx];
            has_color = 1;
        } else if (str_eq(at.name, STR("tint"))) (void)str_parse_f64(at.value, &tint);
    }
    if (is_auto || !has_color) return 0;
    if (out_rgb) *out_rgb = shs_apply_tint(rgb, tint);
    return 1;
}

static void shs_xlsx_parse_xf_attrs(XmlReader *xr, const XlsxStylePart *fonts, i32 font_n,
                                    const XlsxStylePart *fills, i32 fill_n,
                                    const XlsxStylePart *borders, i32 border_n, NoteCellStyle *out) {
    mem_zero(out, sizeof(*out));
    i64 fid = 0, lid = 0, bid = 0;
    b32 app_f = 1, app_l = 1, app_b = 1;
    XmlTok at;
    while (shs_next_attr(xr, &at)) {
        if (str_eq(at.name, STR("fontId"))) (void)str_parse_i64(at.value, &fid);
        else if (str_eq(at.name, STR("fillId"))) (void)str_parse_i64(at.value, &lid);
        else if (str_eq(at.name, STR("borderId"))) (void)str_parse_i64(at.value, &bid);
        else if (str_eq(at.name, STR("applyFont")) && shs_xlsx_attr_is_false(at.value)) app_f = 0;
        else if (str_eq(at.name, STR("applyFill")) && shs_xlsx_attr_is_false(at.value)) app_l = 0;
        else if (str_eq(at.name, STR("applyBorder")) && shs_xlsx_attr_is_false(at.value)) app_b = 0;
    }
    if (app_f && fid >= 0 && fid < (i64)font_n) {
        out->fg_rgb = fonts[fid].rgb;
        out->flags |= fonts[fid].flags;
    }
    if (app_l && lid >= 0 && lid < (i64)fill_n) {
        out->bg_rgb = fills[lid].rgb;
        out->flags |= fills[lid].flags;
    }
    if (app_b && bid >= 0 && bid < (i64)border_n) out->flags |= borders[bid].flags;
}

static b32 shs_xlsx_begin_part(XlsxStylePart *arr, i32 *io_n, XmlTokKind kind) {
    if (*io_n < SHS_XLSX_MAX_PARTS) mem_zero(&arr[(*io_n)++], sizeof(XlsxStylePart));
    return (kind == XML_OPEN_TAG && *io_n <= SHS_XLSX_MAX_PARTS) ? 1 : 0;
}

static u16 shs_xlsx_tag_bit(Str name, b32 is_border) {
    if (is_border) {
        if (str_eq(name, STR("top"))) return (u16)NCELL_F_BORDER_T;
        if (str_eq(name, STR("bottom"))) return (u16)NCELL_F_BORDER_B;
        if (str_eq(name, STR("left"))) return (u16)NCELL_F_BORDER_L;
        if (str_eq(name, STR("right"))) return (u16)NCELL_F_BORDER_R;
        return 0u;
    }
    if (str_eq(name, STR("b"))) return (u16)NCELL_F_BOLD;
    if (str_eq(name, STR("i"))) return (u16)NCELL_F_ITALIC;
    if (str_eq(name, STR("u"))) return (u16)NCELL_F_UNDERLINE;
    return str_eq(name, STR("strike")) ? (u16)NCELL_F_STRIKE : 0u;
}

static void xlsx_parse_styles_xml(XlsxStyleTable *tbl, Str styles_xml, Str theme_xml, Arena *a) {
    if (!tbl || styles_xml.len <= 0) return;
    u32 theme_rgb[SHS_XLSX_THEME_COUNT];
    xlsx_parse_theme_xml(theme_xml, theme_rgb);
    ArenaTemp sc = scratch_begin(&a, 1);
    XlsxStylePart *fonts = arena_push(sc.arena, XlsxStylePart, SHS_XLSX_MAX_PARTS);
    XlsxStylePart *fills = arena_push(sc.arena, XlsxStylePart, SHS_XLSX_MAX_PARTS);
    XlsxStylePart *borders = arena_push(sc.arena, XlsxStylePart, SHS_XLSX_MAX_PARTS);
    i32 font_n = 0, fill_n = 0, border_n = 0, sec = SHS_XLSX_SEC_NONE;
    b32 in_item = 0, in_solid = 0;
    XmlReader xr = xml_reader_from_str(styles_xml);
    XmlTok tok, at;
    while (xml_next(&xr, &tok)) {
        if (tok.kind == XML_OPEN_TAG || tok.kind == XML_SELF_CLOSE_TAG) {
            if (sec == SHS_XLSX_SEC_NONE) {
                if (tok.kind != XML_OPEN_TAG) continue;
                if (str_eq(tok.name, STR("fonts"))) sec = SHS_XLSX_SEC_FONTS;
                else if (str_eq(tok.name, STR("fills"))) sec = SHS_XLSX_SEC_FILLS;
                else if (str_eq(tok.name, STR("borders"))) sec = SHS_XLSX_SEC_BORDERS;
                else if (str_eq(tok.name, STR("cellXfs"))) sec = SHS_XLSX_SEC_CELLXFS;
                else if (str_eq(tok.name, STR("cellStyleXfs")) || str_eq(tok.name, STR("dxfs"))) sec = SHS_XLSX_SEC_SKIP;
            } else if (sec == SHS_XLSX_SEC_FONTS) {
                if (str_eq(tok.name, STR("font"))) in_item = shs_xlsx_begin_part(fonts, &font_n, tok.kind);
                else if (in_item && font_n > 0) {
                    XlsxStylePart *f = &fonts[font_n - 1];
                    u16 bit = shs_xlsx_tag_bit(tok.name, 0);
                    if (bit != 0u) {
                        b32 on = 1;
                        while (shs_next_attr(&xr, &at)) {
                            if (str_eq(at.name, STR("val")) && (shs_xlsx_attr_is_false(at.value) || str_eq_nocase(at.value, STR("none")))) on = 0;
                        }
                        if (on) f->flags |= bit;
                    } else if (str_eq(tok.name, STR("color")) && shs_xlsx_parse_color_attrs(&xr, theme_rgb, &f->rgb)) f->flags |= (u16)NCELL_F_HAS_FG;
                }
            } else if (sec == SHS_XLSX_SEC_FILLS) {
                if (str_eq(tok.name, STR("fill"))) {
                    in_item = shs_xlsx_begin_part(fills, &fill_n, tok.kind);
                    in_solid = 0;
                } else if (in_item && str_eq(tok.name, STR("patternFill"))) {
                    in_solid = 0;
                    while (shs_next_attr(&xr, &at)) {
                        if (str_eq(at.name, STR("patternType")) && str_eq_nocase(at.value, STR("solid"))) in_solid = 1;
                    }
                    if (tok.kind == XML_SELF_CLOSE_TAG) in_solid = 0;
                } else if (in_item && in_solid && fill_n > 0 && str_eq(tok.name, STR("fgColor")) &&
                           shs_xlsx_parse_color_attrs(&xr, theme_rgb, &fills[fill_n - 1].rgb)) fills[fill_n - 1].flags |= (u16)NCELL_F_HAS_BG;
            } else if (sec == SHS_XLSX_SEC_BORDERS) {
                if (str_eq(tok.name, STR("border"))) in_item = shs_xlsx_begin_part(borders, &border_n, tok.kind);
                else if (in_item && border_n > 0) {
                    u16 bit = shs_xlsx_tag_bit(tok.name, 1);
                    while (bit != 0u && shs_next_attr(&xr, &at)) {
                        if (str_eq(at.name, STR("style")) && shs_str_non_none(at.value)) borders[border_n - 1].flags |= bit;
                    }
                }
            } else if (sec == SHS_XLSX_SEC_CELLXFS) {
                if (str_eq(tok.name, STR("xf"))) {
                    NoteCellStyle cs;
                    shs_xlsx_parse_xf_attrs(&xr, fonts, font_n, fills, fill_n, borders, border_n, &cs);
                    b32 ok = shs_dyn_grow((void **)&tbl->xfs, &tbl->xf_cap, tbl->xf_count, SHS_XLSX_MAX_XFS, sizeof(NoteCellStyle));
                    if (ok) tbl->xfs[tbl->xf_count++] = cs;
                    in_item = (tok.kind == XML_OPEN_TAG && ok);
                } else if (in_item && tbl->xf_count > 0 && str_eq(tok.name, STR("alignment"))) {
                    while (shs_next_attr(&xr, &at)) {
                        if (!str_eq(at.name, STR("horizontal"))) continue;
                        if (str_eq_nocase(at.value, STR("left"))) tbl->xfs[tbl->xf_count - 1].align = (u8)NCELL_ALIGN_LEFT;
                        else if (str_eq_nocase(at.value, STR("center")) || str_eq_nocase(at.value, STR("centerContinuous"))) tbl->xfs[tbl->xf_count - 1].align = (u8)NCELL_ALIGN_CENTER;
                        else if (str_eq_nocase(at.value, STR("right"))) tbl->xfs[tbl->xf_count - 1].align = (u8)NCELL_ALIGN_RIGHT;
                    }
                }
            }
        } else if (tok.kind == XML_CLOSE_TAG) {
            if ((sec == SHS_XLSX_SEC_FONTS && str_eq(tok.name, STR("fonts"))) ||
                (sec == SHS_XLSX_SEC_FILLS && str_eq(tok.name, STR("fills"))) ||
                (sec == SHS_XLSX_SEC_BORDERS && str_eq(tok.name, STR("borders"))) ||
                (sec == SHS_XLSX_SEC_CELLXFS && str_eq(tok.name, STR("cellXfs"))) ||
                (sec == SHS_XLSX_SEC_SKIP && (str_eq(tok.name, STR("cellStyleXfs")) || str_eq(tok.name, STR("dxfs"))))) sec = SHS_XLSX_SEC_NONE;
            else if (str_eq(tok.name, STR("font")) || str_eq(tok.name, STR("fill")) ||
                     str_eq(tok.name, STR("border")) || str_eq(tok.name, STR("xf"))) {
                in_item = 0;
                in_solid = 0;
            } else if (str_eq(tok.name, STR("patternFill"))) in_solid = 0;
        }
    }
    scratch_end(sc);
}

static b32 xlsx_style_find_xf(const XlsxStyleTable *tbl, i32 xf_idx, NoteCellStyle *out_style) {
    if (out_style) mem_zero(out_style, sizeof(*out_style));
    if (!tbl || xf_idx < 0 || xf_idx >= tbl->xf_count || note_cell_style_is_empty(&tbl->xfs[xf_idx])) return 0;
    if (out_style) *out_style = tbl->xfs[xf_idx];
    return 1;
}

static inline i32 xlsx_col_width_to_px(f64 excel_w) {
    return (excel_w > 0.0) ? i32_clamp(NSH_COL_MIN_PX, (i32)(excel_w * SHS_XLSX_COL_W_MUL + SHS_XLSX_COL_W_ADD + 0.5), NSH_COL_MAX_PX) : 0;
}

static void shs_record_cell_style(NoteSheetStyles *sh_st, const NoteCellStyle *cs, i32 col_start, i32 rep,
                                  b32 has_val, u16 *cell_sids, i32 max_cols, i32 *io_style_max, i32 *io_max_col) {
    if (!sh_st || !cs || !cell_sids || col_start < 0 || col_start >= max_cols || rep <= 0) return;
    if (!has_val && rep > SHS_MAX_EMPTY_STYLED_REP) return;
    u16 sid = note_sheet_styles_intern(sh_st, *cs);
    if (sid == 0u) return;
    i32 end_c = i32_min(max_cols, col_start + rep);
    for (i32 k = col_start; k < end_c; ++k) cell_sids[k] = sid;
    if (end_c > *io_style_max) *io_style_max = end_c;
    if (!has_val && shs_style_is_visible_empty(cs) && end_c > *io_max_col) *io_max_col = end_c;
}

static void xlsx_parse_col_tag(XmlReader *xr, const XlsxStyleTable *stbl, NoteSheetStyles *sh_st) {
    i64 cmin = 0, cmax = 0, sxf = IDX_NONE;
    f64 w = 0.0;
    XmlTok at;
    while (shs_next_attr(xr, &at)) {
        if (str_eq(at.name, STR("min"))) (void)str_parse_i64(at.value, &cmin);
        else if (str_eq(at.name, STR("max"))) (void)str_parse_i64(at.value, &cmax);
        else if (str_eq(at.name, STR("width"))) (void)str_parse_f64(at.value, &w);
        else if (str_eq(at.name, STR("style"))) (void)str_parse_i64(at.value, &sxf);
    }
    if (!sh_st || cmin < 1 || cmax < cmin || cmax > (i64)NOTE_TBL_MAX_COLS) return;
    i32 px = xlsx_col_width_to_px(w);
    NoteCellStyle cs;
    u16 sid = (stbl && sxf >= 0 && xlsx_style_find_xf(stbl, (i32)sxf, &cs)) ? note_sheet_styles_intern(sh_st, cs) : 0u;
    for (i32 c = (i32)cmin - 1; c < (i32)cmax; ++c) {
        if (px > 0) note_sheet_styles_set_col_width(sh_st, c, px);
        if (sid != 0u) note_sheet_styles_set_col_id(sh_st, c, sid);
    }
}

static void ods_parse_col_tag(XmlReader *xr, const OdsStyleTable *stbl, NoteSheetStyles *sh_st,
                              i32 max_rep, i32 max_cols, i32 *io_col_idx) {
    i32 rep = 1;
    Str cname = STR_EMPTY, def_st = STR_EMPTY;
    XmlTok at;
    while (shs_next_attr(xr, &at)) {
        if (str_eq(at.name, STR("number-columns-repeated"))) {
            i64 r = 1;
            if (str_parse_i64(at.value, &r) && r > 0) rep = (i32)i64_min(r, (i64)max_rep);
        } else if (str_eq(at.name, STR("style-name"))) cname = at.value;
        else if (str_eq(at.name, STR("default-cell-style-name"))) def_st = at.value;
    }
    if (sh_st && stbl && rep <= SHS_MAX_EMPTY_STYLED_REP) {
        i32 cw = ods_style_find_col_w(stbl, cname);
        NoteCellStyle cs;
        u16 dsid = ods_style_find_cell(stbl, def_st, &cs) ? note_sheet_styles_intern(sh_st, cs) : 0u;
        i32 end_c = i32_min(NOTE_TBL_MAX_COLS, *io_col_idx + rep);
        for (i32 c = *io_col_idx; c < end_c; ++c) {
            if (cw > 0) note_sheet_styles_set_col_width(sh_st, c, cw);
            if (dsid != 0u) note_sheet_styles_set_col_id(sh_st, c, dsid);
        }
    }
    *io_col_idx = i32_min(max_cols, *io_col_idx + rep);
}

/* ---- ODS Styled Export Helpers ---- */

static b32 shs_ods_emit_cell_style_def(XmlBuf *out, i32 si, i32 pid, const NoteCellStyle *cs) {
    b32 ok = shs_xbuf_fmt(out, "<style:style style:name=\"s%d_ce%d\" style:family=\"table-cell\">", si, pid);
    u16 fl = cs->flags;
    if (ok && (fl & (u16)SHS_VIS_EMPTY_FLAGS) != 0u) {
        ok = xml_buf_append_cstr(out, "<style:table-cell-properties");
        if (ok && (fl & (u16)NCELL_F_HAS_BG) != 0u) {
            ok = xml_buf_append_cstr(out, " fo:background-color=\"") && shs_append_hex_rgb(out, cs->bg_rgb, 1, 0) && xml_buf_append_cstr(out, "\"");
        }
        if (ok && (fl & (u16)NCELL_F_BORDER_ALL) == (u16)NCELL_F_BORDER_ALL) ok = xml_buf_append_cstr(out, " fo:border=\"0.06pt solid #404040\"");
        else {
            if (ok && (fl & (u16)NCELL_F_BORDER_T) != 0u) ok = xml_buf_append_cstr(out, " fo:border-top=\"0.06pt solid #404040\"");
            if (ok && (fl & (u16)NCELL_F_BORDER_B) != 0u) ok = xml_buf_append_cstr(out, " fo:border-bottom=\"0.06pt solid #404040\"");
            if (ok && (fl & (u16)NCELL_F_BORDER_L) != 0u) ok = xml_buf_append_cstr(out, " fo:border-left=\"0.06pt solid #404040\"");
            if (ok && (fl & (u16)NCELL_F_BORDER_R) != 0u) ok = xml_buf_append_cstr(out, " fo:border-right=\"0.06pt solid #404040\"");
        }
        ok = ok && xml_buf_append_cstr(out, "/>");
    }
    if (ok && (fl & (u16)SHS_FONT_STYLE_FLAGS) != 0u) {
        ok = xml_buf_append_cstr(out, "<style:text-properties");
        if (ok && (fl & (u16)NCELL_F_HAS_FG) != 0u) {
            ok = xml_buf_append_cstr(out, " fo:color=\"") && shs_append_hex_rgb(out, cs->fg_rgb, 1, 0) && xml_buf_append_cstr(out, "\"");
        }
        if (ok && (fl & (u16)NCELL_F_BOLD) != 0u) ok = xml_buf_append_cstr(out, " fo:font-weight=\"bold\"");
        if (ok && (fl & (u16)NCELL_F_ITALIC) != 0u) ok = xml_buf_append_cstr(out, " fo:font-style=\"italic\"");
        if (ok && (fl & (u16)NCELL_F_UNDERLINE) != 0u) ok = xml_buf_append_cstr(out, " style:text-underline-style=\"solid\"");
        if (ok && (fl & (u16)NCELL_F_STRIKE) != 0u) ok = xml_buf_append_cstr(out, " style:text-line-through-style=\"solid\"");
        ok = ok && xml_buf_append_cstr(out, "/>");
    }
    if (ok && cs->align != (u8)NCELL_ALIGN_AUTO) {
        ok = shs_xbuf_fmt(out, "<style:paragraph-properties fo:text-align=\"%s\"/>", shs_align_str(cs->align, 1));
    }
    return ok && xml_buf_append_cstr(out, "</style:style>");
}

static b32 ods_emit_auto_styles(XmlBuf *out, const NoteSheetStyles *const *sheet_styles, i32 count) {
    b32 any = 0;
    for (i32 si = 0; si < count && !any; ++si) any = shs_sheet_styles_has_any(sheet_styles[si]);
    if (!any) return 1;
    b32 ok = xml_buf_append_cstr(out, "<office:automatic-styles>");
    for (i32 si = 0; ok && si < count; ++si) {
        const NoteSheetStyles *st = sheet_styles[si];
        if (!st) continue;
        for (i32 p = 1; ok && p < st->palette_count; ++p) {
            if (!note_cell_style_is_empty(&st->palette[p])) ok = shs_ods_emit_cell_style_def(out, si, p, &st->palette[p]);
        }
        for (i32 c = 0; ok && c < NOTE_TBL_MAX_COLS; ++c) {
            if (st->col_width_px[c] > 0) {
                ok = shs_xbuf_fmt(out, "<style:style style:name=\"s%d_co%d\" style:family=\"table-column\">"
                                  "<style:table-column-properties style:column-width=\"%.2fpt\"/></style:style>",
                                  si, c, (f64)st->col_width_px[c] * SHS_ODS_PX_TO_PT);
            }
        }
    }
    return ok && xml_buf_append_cstr(out, "</office:automatic-styles>");
}

static b32 ods_emit_table_cols(XmlBuf *out, i32 si, const NoteSheetStyles *st) {
    if (!st) return 1;
    i32 max_c = IDX_NONE;
    for (i32 c = NOTE_TBL_MAX_COLS - 1; c >= 0; --c) {
        if (st->col_width_px[c] > 0 || !sheet_style_h_is_nil(st->col_default[c])) {
            max_c = c;
            break;
        }
    }
    for (i32 c = 0; c <= max_c; ++c) {
        if (st->col_width_px[c] <= 0 && sheet_style_h_is_nil(st->col_default[c])) {
            i32 run = 1;
            while (c + 1 <= max_c && st->col_width_px[c + 1] <= 0 && sheet_style_h_is_nil(st->col_default[c + 1])) {
                run++;
                c++;
            }
            b32 ok = (run == 1) ? xml_buf_append_cstr(out, "<table:table-column/>")
                : shs_xbuf_fmt(out, "<table:table-column table:number-columns-repeated=\"%d\"/>", run);
            if (!ok) return 0;
            continue;
        }
        b32 ok = xml_buf_append_cstr(out, "<table:table-column");
        if (ok && st->col_width_px[c] > 0) ok = shs_xbuf_fmt(out, " table:style-name=\"s%d_co%d\"", si, c);
        if (ok && !sheet_style_h_is_nil(st->col_default[c])) ok = shs_xbuf_fmt(out, " table:default-cell-style-name=\"s%d_ce%u\"", si, (u32)sheet_style_h_raw(st->col_default[c]));
        if (!ok || !xml_buf_append_cstr(out, "/>")) return 0;
    }
    return 1;
}

static inline b32 ods_emit_styled_cell_attrs(XmlBuf *out, i32 sheet_idx, u16 sid) {
    return (sid == 0u) ? 1 : shs_xbuf_fmt(out, " table:style-name=\"s%d_ce%u\"", sheet_idx, (u32)sid);
}

/* ---- XLSX Styled Export Helpers ---- */

static inline u16 xlsx_export_style_xf(const XlsxExportStyleMap *map, i32 sheet_idx, u16 sid) {
    if (!map || !map->has_styles || sid == 0u || sheet_idx < 0 || sheet_idx >= NOTE_SHEET_MAX_COUNT) return 0u;
    return (map->sheet_xf[sheet_idx] && (i32)sid < map->sheet_cap[sheet_idx]) ? map->sheet_xf[sheet_idx][sid] : 0u;
}

static b32 xlsx_emit_sheet_cols(XmlBuf *out, const NoteSheetStyles *st) {
    if (!st) return 1;
    b32 any = 0;
    for (i32 c = 0; c < NOTE_TBL_MAX_COLS && !any; ++c) any = (st->col_width_px[c] > 0);
    if (!any) return 1;
    if (!xml_buf_append_cstr(out, "<cols>")) return 0;
    for (i32 c = 0; c < NOTE_TBL_MAX_COLS; ++c) {
        if (st->col_width_px[c] <= 0) continue;
        f64 w = f64_max(SHS_XLSX_COL_W_MIN, ((f64)st->col_width_px[c] - SHS_XLSX_COL_W_ADD) / SHS_XLSX_COL_W_MUL);
        if (!shs_xbuf_fmt(out, "<col min=\"%d\" max=\"%d\" width=\"%.2f\" customWidth=\"1\"/>", c + 1, c + 1, w)) return 0;
    }
    return xml_buf_append_cstr(out, "</cols>");
}

static i32 shs_xlsx_intern_part(XlsxStylePart *arr, i32 *io_n, i32 start, u16 flags, u32 rgb) {
    if (flags == 0u) return 0;
    for (i32 i = start; i < *io_n; ++i) {
        if (arr[i].flags == flags && arr[i].rgb == rgb) return i;
    }
    if (*io_n >= SHS_XLSX_MAX_PARTS) return 0;
    i32 id = (*io_n)++;
    arr[id].rgb = rgb;
    arr[id].flags = flags;
    return id;
}

static b32 shs_xlsx_emit_border_side(XmlBuf *out, const char *side, b32 on) {
    return on ? shs_xbuf_fmt(out, "<%s style=\"thin\"><color rgb=\"FF404040\"/></%s>", side, side)
              : shs_xbuf_fmt(out, "<%s/>", side);
}

static b32 xlsx_emit_styles_xml(XmlBuf *out, Arena *a, const NoteSheetStyles *const *sheet_styles,
                                i32 count, XlsxExportStyleMap *out_map) {
    mem_zero(out_map, sizeof(*out_map));
    ArenaTemp sc = scratch_begin(&a, 1);
    XlsxStylePart *fonts = arena_push(sc.arena, XlsxStylePart, SHS_XLSX_MAX_PARTS);
    XlsxStylePart *fills = arena_push(sc.arena, XlsxStylePart, SHS_XLSX_MAX_PARTS);
    XlsxStylePart *borders = arena_push(sc.arena, XlsxStylePart, SHS_XLSX_MAX_PARTS);
    XlsxExportXfRec *xfs = arena_push(sc.arena, XlsxExportXfRec, SHS_XLSX_MAX_XFS);
    i32 font_n = 1, fill_n = SHS_XLSX_BUILTIN_FILLS, border_n = 1, xf_n = 1;

    for (i32 si = 0; si < count && si < NOTE_SHEET_MAX_COUNT; ++si) {
        const NoteSheetStyles *st = sheet_styles[si];
        if (!st || st->palette_count <= 1) continue;
        u16 *smap = arena_push(a, u16, st->palette_count);
        out_map->sheet_xf[si] = smap;
        out_map->sheet_cap[si] = st->palette_count;
        for (i32 p = 1; p < st->palette_count; ++p) {
            NoteCellStyle cs = st->palette[p];
            if (note_cell_style_is_empty(&cs)) continue;
            i32 found = IDX_NONE;
            for (i32 x = 1; x < xf_n && found < 0; ++x) {
                if (note_cell_style_eq(&xfs[x].style, &cs)) found = x;
            }
            if (found < 0 && xf_n < SHS_XLSX_MAX_XFS) {
                found = xf_n++;
                xfs[found].style = cs;
                u16 ffl = (u16)(cs.flags & (u16)SHS_FONT_STYLE_FLAGS);
                xfs[found].font_id = shs_xlsx_intern_part(fonts, &font_n, 1, ffl, ((ffl & (u16)NCELL_F_HAS_FG) != 0u) ? (cs.fg_rgb & (u32)SHS_RGB_MASK) : 0u);
                xfs[found].fill_id = shs_xlsx_intern_part(fills, &fill_n, SHS_XLSX_BUILTIN_FILLS, (u16)(cs.flags & (u16)NCELL_F_HAS_BG), cs.bg_rgb & (u32)SHS_RGB_MASK);
                xfs[found].border_id = shs_xlsx_intern_part(borders, &border_n, 1, (u16)(cs.flags & (u16)NCELL_F_BORDER_ALL), 0u);
            }
            if (found > 0) smap[p] = (u16)found;
        }
    }
    if (xf_n <= 1) {
        scratch_end(sc);
        return 1;
    }
    out_map->xf_count = xf_n;
    out_map->has_styles = 1;
    b32 ok = xml_buf_append_cstr(out, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">") &&
        shs_xbuf_fmt(out, "<fonts count=\"%d\"><font><sz val=\"11\"/><name val=\"Calibri\"/></font>", font_n);
    for (i32 i = 1; ok && i < font_n; ++i) {
        ok = xml_buf_append_cstr(out, "<font>");
        if (ok && (fonts[i].flags & (u16)NCELL_F_BOLD) != 0u) ok = xml_buf_append_cstr(out, "<b/>");
        if (ok && (fonts[i].flags & (u16)NCELL_F_ITALIC) != 0u) ok = xml_buf_append_cstr(out, "<i/>");
        if (ok && (fonts[i].flags & (u16)NCELL_F_UNDERLINE) != 0u) ok = xml_buf_append_cstr(out, "<u/>");
        if (ok && (fonts[i].flags & (u16)NCELL_F_STRIKE) != 0u) ok = xml_buf_append_cstr(out, "<strike/>");
        ok = ok && xml_buf_append_cstr(out, "<sz val=\"11\"/>");
        if (ok && (fonts[i].flags & (u16)NCELL_F_HAS_FG) != 0u) {
            ok = xml_buf_append_cstr(out, "<color rgb=\"") && shs_append_hex_rgb(out, fonts[i].rgb, 0, 1) && xml_buf_append_cstr(out, "\"/>");
        }
        ok = ok && xml_buf_append_cstr(out, "<name val=\"Calibri\"/></font>");
    }
    ok = ok && shs_xbuf_fmt(out, "</fonts><fills count=\"%d\"><fill><patternFill patternType=\"none\"/></fill>"
        "<fill><patternFill patternType=\"gray125\"/></fill>", fill_n);
    for (i32 i = SHS_XLSX_BUILTIN_FILLS; ok && i < fill_n; ++i) {
        ok = xml_buf_append_cstr(out, "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"") &&
             shs_append_hex_rgb(out, fills[i].rgb, 0, 1) && xml_buf_append_cstr(out, "\"/><bgColor indexed=\"64\"/></patternFill></fill>");
    }
    ok = ok && shs_xbuf_fmt(out, "</fills><borders count=\"%d\"><border><left/><right/><top/><bottom/><diagonal/></border>", border_n);
    for (i32 i = 1; ok && i < border_n; ++i) {
        u16 bf = borders[i].flags;
        ok = xml_buf_append_cstr(out, "<border>") &&
             shs_xlsx_emit_border_side(out, "left", (bf & (u16)NCELL_F_BORDER_L) != 0u) &&
             shs_xlsx_emit_border_side(out, "right", (bf & (u16)NCELL_F_BORDER_R) != 0u) &&
             shs_xlsx_emit_border_side(out, "top", (bf & (u16)NCELL_F_BORDER_T) != 0u) &&
             shs_xlsx_emit_border_side(out, "bottom", (bf & (u16)NCELL_F_BORDER_B) != 0u) &&
             xml_buf_append_cstr(out, "<diagonal/></border>");
    }
    ok = ok && shs_xbuf_fmt(out, "</borders><cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
        "<cellXfs count=\"%d\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/>", xf_n);
    for (i32 i = 1; ok && i < xf_n; ++i) {
        const XlsxExportXfRec *xr = &xfs[i];
        ok = shs_xbuf_fmt(out, "<xf numFmtId=\"0\" fontId=\"%d\" fillId=\"%d\" borderId=\"%d\" xfId=\"0\"", xr->font_id, xr->fill_id, xr->border_id);
        if (ok && xr->font_id > 0) ok = xml_buf_append_cstr(out, " applyFont=\"1\"");
        if (ok && xr->fill_id > 0) ok = xml_buf_append_cstr(out, " applyFill=\"1\"");
        if (ok && xr->border_id > 0) ok = xml_buf_append_cstr(out, " applyBorder=\"1\"");
        if (ok && xr->style.align != (u8)NCELL_ALIGN_AUTO) {
            ok = shs_xbuf_fmt(out, " applyAlignment=\"1\"><alignment horizontal=\"%s\"/></xf>", shs_align_str(xr->style.align, 0));
        } else {
            ok = ok && xml_buf_append_cstr(out, "/>");
        }
    }
    ok = ok && xml_buf_append_cstr(out, "</cellXfs></styleSheet>");
    scratch_end(sc);
    return ok;
}
