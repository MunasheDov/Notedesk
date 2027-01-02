#pragma once

/*
 * app/note_codec_xlsx.h — Pure-C11 Multi-Sheet XLSX & ODS Workbook Codecs.
 *
 * Implements NoteFormatCodec backends for OOXML (.xlsx) and OpenDocument (.ods):
 *  - Multi-sheet import/export via NoteSheetBook (sheet 0 loaded into NoteDoc as CSV)
 *  - Cached value reading (<v> / office:value / <text:p>) with =<formula> fallback
 *    when cached value is absent (no live formula recalculation engine)
 *  - Repeat-bomb & sparse-coordinate guards for both XLSX and ODS
 *  - Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_zip.h"
#include "base/base_xml.h"
#include "app/note_codec.h"
#include "app/note_codec_sheet_style.h"

enum {
    XLSX_MAX_IMPORT_BYTES   = 64 * 1024 * 1024, XLSX_MAX_PART_BYTES     = 32 * 1024 * 1024,
    XLSX_MAX_COLS           = 256,              XLSX_MAX_ROWS           = 200000,
    XLSX_MAX_EMPTY_ROW_GAP  = 64,               XLSX_MAX_SHARED_STRINGS = 262144,
    XLSX_SS_INIT_CAP        = 64,               XLSX_MAX_RELS           = 256,
    XLSX_ALPHA_BASE         = 26,               XLSX_GROW_MUL           = 2,
    XLSX_COL_REF_CAP        = 32,               XLSX_ZIP_MAGIC_LEN      = 4,
    XLSX_NUM_MAX_LEN        = 24,               XLSX_PREVIEW_MAX_ROWS   = 10,
    XLSX_PREVIEW_NAMES_MAX  = 6,                ODS_MAX_ROW_REPEAT      = 1024,
    ODS_MAX_COL_REPEAT      = 256,              ODS_MAX_SPACE_REPEAT    = 64,
    XLSX_BOM_LEN            = 3,                XLSX_BOM_B0             = 0xEFu,
    XLSX_BOM_B1             = 0xBBu,            XLSX_BOM_B2             = 0xBFu,
    XLSX_SUB_NONE           = 0,                XLSX_SUB_V              = 1,
    XLSX_SUB_F              = 2,                XLSX_SUB_IS             = 3,
    XLSX_SUB_T              = 4,
};

static const u8 kCodecZipMagic[XLSX_ZIP_MAGIC_LEN] = { 'P', 'K', 0x03u, 0x04u };
static const char kXlsxXmlHdr[] = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";

typedef struct { Str id; Str target; } XlsxRel;
typedef struct { Str name; Str path; } XlsxSheetRef;
typedef struct { Str *items; i32 count; i32 cap; } XlsxStrList;
typedef struct { Str name; Str csv; const NoteSheetStyles *styles; } XlsxExportSheet;
typedef struct { Str *cells; u16 *cell_sids; ArenaTemp rtmp; i64 pending_empty, csv_row; i32 max_col, style_max_col, emitted; u16 row_sid; b32 has_text; } XlsxRowEmit;
typedef struct { NoteSheetBook **sheets; NoteDoc *doc; XmlBuf *preview_csv; Str *preview_names; const OdsStyleTable *styles; i32 max_rows, sheet_count; } OdsParseOut;

/* ---- Shared Buffer, ZIP, XML & RFC-4180 CSV Helpers ---- */

static inline Str xlsx_xbuf_str(const XmlBuf *b) { return (b && b->data && b->len > 0) ? str_make(b->data, b->len) : STR_EMPTY; }
static inline b32 xlsx_xbuf_char(XmlBuf *b, u8 ch) { return xml_buf_append_raw(b, str_make(&ch, 1)); }
static inline void xlsx_add_empty(i64 *p, i64 n) { if (n > 0) *p = i64_min(*p + n, (i64)XLSX_MAX_EMPTY_ROW_GAP + 1); }

static i32 xlsx_parse_rep(Str s, i32 max_val) {
    i64 r = 1;
    return (str_parse_i64(s, &r) && r > 0) ? (i32)i64_min(r, (i64)max_val) : 1;
}

#define xlsx_xbuf_fmt shs_xbuf_fmt
#define xlsx_next_attr shs_next_attr

static void xlsx_read_pair_attrs(XmlReader *r, Arena *a, Str k1, Str *v1, Str k2, Str *v2) {
    *v1 = STR_EMPTY;
    *v2 = STR_EMPTY;
    XmlTok at;
    while (xlsx_next_attr(r, &at)) {
        if (str_eq(at.name, k1)) *v1 = xml_unescape(a, at.value);
        else if (str_eq(at.name, k2)) *v2 = xml_unescape(a, at.value);
    }
}

static b32 xlsx_zip_extract_part(const ZipArchive *za, Str path, Arena *a, Str *out_xml) {
    *out_xml = STR_EMPTY;
    const ZipEntry *ent = zip_find(za, path);
    if (!ent) return 0;
    ArenaTemp sub = scratch_begin(&a, 1);
    b32 ok = zip_extract(za, ent, a, sub.arena, XLSX_MAX_PART_BYTES, out_xml);
    scratch_end(sub);
    return ok;
}

static void xlsx_append_xml_tok(XmlBuf *dst, Arena *a, const XmlTok *tok) {
    if (tok->kind == XML_CDATA) {
        xml_buf_append_raw(dst, tok->value);
        return;
    }
    ArenaTemp utmp = arena_temp_begin(a);
    xml_buf_append_raw(dst, xml_unescape(a, tok->value));
    arena_temp_end(utmp);
}

static b32 xlsx_parse_cell_ref(Str ref, i32 *out_col) {
    isize i = 0;
    i32 col = 0;
    while (i < ref.len && ascii_is_alpha(ref.data[i])) {
        i32 d = (i32)(ascii_upper(ref.data[i]) - 'A') + 1;
        if (col <= XLSX_MAX_COLS) col = col * XLSX_ALPHA_BASE + d;
        i++;
    }
    if (i == 0) return 0;
    *out_col = col - 1;
    return 1;
}

static Str xlsx_format_cell_ref(i32 col, i32 row_1based, char *dst, isize cap) {
    char letters[XLSX_COL_REF_CAP];
    i32 n = 0;
    i32 c = (col >= 0) ? col : 0;
    do {
        letters[n++] = (char)('A' + (c % XLSX_ALPHA_BASE));
        c = (c / XLSX_ALPHA_BASE) - 1;
    } while (c >= 0 && n < XLSX_COL_REF_CAP - 1);
    StrBuf sb = sb_from_buf(dst, cap);
    while (n > 0) sb_char(&sb, letters[--n]);
    sb_fmt(&sb, "%d", row_1based);
    return str_make(sb.buf, sb.len);
}

static b32 xlsx_is_numeric_cell(Str s) {
    if (s.len <= 0 || s.len > XLSX_NUM_MAX_LEN) return 0;
    isize i = (s.data[0] == '-') ? 1 : 0;
    if (i >= s.len || (s.data[i] == '0' && i + 1 < s.len && ascii_is_digit(s.data[i + 1]))) return 0;
    isize ds = i;
    while (i < s.len && ascii_is_digit(s.data[i])) i++;
    b32 any = (i > ds);
    if (i < s.len && s.data[i] == '.') {
        isize fs = ++i;
        while (i < s.len && ascii_is_digit(s.data[i])) i++;
        any = any || (i > fs);
    }
    if (!any) return 0;
    if (i < s.len && (s.data[i] == 'e' || s.data[i] == 'E')) {
        if (++i < s.len && (s.data[i] == '+' || s.data[i] == '-')) i++;
        if (i >= s.len || !ascii_is_digit(s.data[i])) return 0;
        while (i < s.len && ascii_is_digit(s.data[i])) i++;
    }
    return i == s.len;
}

static b32 xlsx_csv_append_cell(XmlBuf *out, Str cell) {
    b32 quote = 0;
    for (isize i = 0; i < cell.len && !quote; ++i) {
        quote = (cell.data[i] == ',' || cell.data[i] == '"' || cell.data[i] == '\n' || cell.data[i] == '\r');
    }
    if (!quote) return xml_buf_append_raw(out, cell);
    if (!xlsx_xbuf_char(out, '"')) return 0;
    isize run = 0;
    for (isize i = 0; i < cell.len; ++i) {
        if (cell.data[i] != '"') continue;
        if (i > run && !xml_buf_append_raw(out, str_make(cell.data + run, i - run))) return 0;
        if (!xml_buf_append_raw(out, STR("\"\""))) return 0;
        run = i + 1;
    }
    if (cell.len > run && !xml_buf_append_raw(out, str_make(cell.data + run, cell.len - run))) return 0;
    return xlsx_xbuf_char(out, '"');
}

static b32 xlsx_row_finish(XlsxRowEmit *re, XmlBuf *out, NoteSheetStyles *sh_st, Arena *a, i32 repeat, i32 max_rows) {
    if (!re->has_text && repeat > SHS_MAX_EMPTY_STYLED_REP) {
        re->max_col = 0;
        re->style_max_col = 0;
        re->row_sid = 0u;
    }
    if (re->max_col <= 0 && re->row_sid != 0u && sh_st && repeat <= SHS_MAX_EMPTY_STYLED_REP &&
        (i32)re->row_sid < sh_st->palette_count && shs_style_is_visible_empty(&sh_st->palette[re->row_sid])) {
        re->max_col = 1;
    }
    if (re->max_col <= 0) {
        xlsx_add_empty(&re->pending_empty, (i64)repeat);
    } else {
        i64 gap = i64_min(re->pending_empty, (i64)XLSX_MAX_EMPTY_ROW_GAP);
        re->pending_empty = 0;
        for (i64 g = 0; g < gap; ++g) xlsx_xbuf_char(out, '\n');
        re->csv_row += gap;
        i32 cnt = re->max_col;
        while (cnt > 0 && re->cells[cnt - 1].len == 0) {
            u16 sid = (re->cell_sids && cnt - 1 < re->style_max_col) ? re->cell_sids[cnt - 1] : 0u;
            if (sh_st && sid > 0u && (i32)sid < sh_st->palette_count &&
                shs_style_is_visible_empty(&sh_st->palette[sid])) break;
            cnt--;
        }
        for (i32 r = 0; r < repeat && re->emitted < XLSX_MAX_ROWS; ++r) {
            for (i32 i = 0; i < cnt; ++i) {
                if (i > 0) xlsx_xbuf_char(out, ',');
                xlsx_csv_append_cell(out, re->cells[i]);
            }
            xlsx_xbuf_char(out, '\n');
            if (sh_st) {
                if (re->row_sid != 0u) note_sheet_styles_set_row_id(sh_st, re->csv_row, re->row_sid);
                for (i32 c = 0; c < re->style_max_col; ++c) {
                    if (re->cell_sids[c] != 0u) note_sheet_styles_set_cell_id(sh_st, re->csv_row, c, re->cell_sids[c]);
                }
            }
            re->csv_row++;
            re->emitted++;
            if (max_rows > 0 && re->emitted >= max_rows) break;
        }
        mem_zero(re->cells, (usize)re->max_col * sizeof(Str));
    }
    if (re->cell_sids && re->style_max_col > 0) mem_zero(re->cell_sids, (usize)re->style_max_col * sizeof(u16));
    re->max_col = 0;
    re->style_max_col = 0;
    re->row_sid = 0u;
    re->has_text = 0;
    arena_temp_end(re->rtmp);
    re->rtmp = arena_temp_begin(a);
    return (max_rows > 0 && re->emitted >= max_rows) || re->emitted >= XLSX_MAX_ROWS;
}

static Str xlsx_make_formula_display(Arena *a, Str fml, b32 strip_odf_prefix) {
    if (fml.len <= 0) return STR_EMPTY;
    if (strip_odf_prefix && fml.data[0] != '=') {
        Cut c = str_cut(fml, '=');
        if (c.ok && c.head.len > 0 && c.head.data[c.head.len - 1] == ':') fml = str_slice(fml, c.head.len, fml.len);
    }
    if (fml.len > 0 && fml.data[0] == '=') return str_clone(a, fml);
    u8 *p = arena_push_raw(a, u8, fml.len + XLSX_GROW_MUL);
    p[0] = '=';
    mem_copy(p + 1, fml.data, (usize)fml.len);
    p[fml.len + 1] = 0u;
    return str_make(p, fml.len + 1);
}

static Str xlsx_csv_read_quoted(Str csv, isize *io_pos, Arena *row_a) {
    isize pos = *io_pos + 1;
    isize fs = pos;
    b32 esc = 0;
    while (pos < csv.len) {
        if (csv.data[pos] != '"') {
            pos++;
            continue;
        }
        if (pos + 1 < csv.len && csv.data[pos + 1] == '"') {
            esc = 1;
            pos += XLSX_GROW_MUL;
            continue;
        }
        break;
    }
    isize fe = pos;
    *io_pos = (pos < csv.len && csv.data[pos] == '"') ? (pos + 1) : pos;
    if (!esc) return str_make(csv.data + fs, fe - fs);
    u8 *dst = arena_push_raw(row_a, u8, (fe - fs) + 1);
    isize on = 0;
    for (isize k = fs; k < fe; ++k) {
        dst[on++] = csv.data[k];
        if (csv.data[k] == '"' && k + 1 < fe && csv.data[k + 1] == '"') k++;
    }
    dst[on] = 0u;
    return str_make(dst, on);
}

static b32 xlsx_csv_next_row(Str csv, isize *io_pos, Arena *row_a, Str *cells, i32 max_cols, i32 *out_count) {
    *out_count = 0;
    isize pos = *io_pos;
    if (pos == 0 && csv.len >= XLSX_BOM_LEN && csv.data[0] == (u8)XLSX_BOM_B0 &&
        csv.data[1] == (u8)XLSX_BOM_B1 && csv.data[XLSX_GROW_MUL] == (u8)XLSX_BOM_B2) pos = XLSX_BOM_LEN;
    if (pos >= csv.len) return 0;
    if (csv.data[pos] == '\r' || csv.data[pos] == '\n') {
        if (csv.data[pos] == '\r' && pos + 1 < csv.len && csv.data[pos + 1] == '\n') pos++;
        *io_pos = pos + 1;
        return 1;
    }
    i32 count = 0;
    for (;;) {
        Str field = STR_EMPTY;
        if (pos < csv.len && csv.data[pos] == '"') {
            field = xlsx_csv_read_quoted(csv, &pos, row_a);
        } else {
            isize fs = pos;
            while (pos < csv.len && csv.data[pos] != ',' && csv.data[pos] != '\n' && csv.data[pos] != '\r') pos++;
            field = str_make(csv.data + fs, pos - fs);
        }
        while (pos < csv.len && csv.data[pos] != ',' && csv.data[pos] != '\n' && csv.data[pos] != '\r') pos++;
        if (count < max_cols) cells[count] = field;
        count++;
        if (pos < csv.len && csv.data[pos] == ',') {
            pos++;
            continue;
        }
        if (pos < csv.len && csv.data[pos] == '\r') pos++;
        if (pos < csv.len && csv.data[pos] == '\n') pos++;
        break;
    }
    *io_pos = pos;
    *out_count = i32_min(count, max_cols);
    return 1;
}

static i32 xlsx_gather_export_sheets(const NoteCodecExportCtx *ctx, Arena *a,
                                     XlsxExportSheet *out_sheets, u8 **out_doc_heap) {
    *out_doc_heap = 0;
    if (ctx->sheets && ctx->sheets->count > 0 && ctx->sheets->sheets) {
        i32 n = i32_min(ctx->sheets->count, NOTE_SHEET_MAX_COUNT);
        for (i32 i = 0; i < n; ++i) {
            const NoteSheetEntry *se = &ctx->sheets->sheets[i];
            out_sheets[i].name = se->name[0] ? str_from_cstr(se->name) : str_fmt(a, "Sheet%d", i + 1);
            out_sheets[i].csv = (se->csv_bytes && se->csv_len > 0) ? str_make(se->csv_bytes, se->csv_len) : STR_EMPTY;
            out_sheets[i].styles = (const NoteSheetStyles *)se->styles;
        }
        return n;
    }
    out_sheets[0].name = STR("Sheet1");
    out_sheets[0].csv = STR_EMPTY;
    out_sheets[0].styles = 0;
    if (ctx->doc && ctx->doc->total_bytes > 0) {
        i64 total = ctx->doc->total_bytes;
        u8 *buf = (u8 *)os_mem_alloc((usize)total);
        if (!buf || doc_read_bytes(ctx->doc, 0, buf, total) != total) {
            os_mem_free(buf);
            return 0;
        }
        *out_doc_heap = buf;
        out_sheets[0].csv = str_make(buf, (isize)total);
    }
    return 1;
}

/* ---- XLSX Import ---- */

static b32 xlsx_strlist_push(XlsxStrList *list, Str s) {
    if (!shs_dyn_grow((void **)&list->items, &list->cap, list->count, XLSX_MAX_SHARED_STRINGS, sizeof(Str))) return 0;
    list->items[list->count++] = s;
    return 1;
}

static void xlsx_parse_shared_strings(const ZipArchive *za, Arena *a, XlsxStrList *out) {
    mem_zero(out, sizeof(*out));
    ArenaTemp ztmp = arena_temp_begin(a);
    Str xml = STR_EMPTY;
    if (!xlsx_zip_extract_part(za, STR("xl/sharedStrings.xml"), a, &xml) || xml.len <= 0) {
        arena_temp_end(ztmp);
        return;
    }
    XmlReader xr = xml_reader_from_str(xml);
    XmlTok tok;
    XmlBuf si_buf = {0};
    b32 in_si = 0, in_t = 0;
    i32 rph_depth = 0;
    while (xml_next(&xr, &tok)) {
        if (tok.kind == XML_OPEN_TAG) {
            if (str_eq(tok.name, STR("si"))) {
                in_si = 1;
                in_t = 0;
                rph_depth = 0;
                si_buf.len = 0;
            } else if (in_si && str_eq(tok.name, STR("rPh"))) rph_depth++;
            else if (in_si && rph_depth == 0 && str_eq(tok.name, STR("t"))) in_t = 1;
        } else if (tok.kind == XML_SELF_CLOSE_TAG && str_eq(tok.name, STR("si"))) xlsx_strlist_push(out, STR_EMPTY);
        else if (tok.kind == XML_CLOSE_TAG) {
            if (str_eq(tok.name, STR("t"))) in_t = 0;
            else if (str_eq(tok.name, STR("rPh")) && rph_depth > 0) rph_depth--;
            else if (str_eq(tok.name, STR("si")) && in_si) {
                xlsx_strlist_push(out, (si_buf.len > 0) ? str_clone(a, xlsx_xbuf_str(&si_buf)) : STR_EMPTY);
                in_si = 0;
                in_t = 0;
            }
        } else if (in_t && (tok.kind == XML_TEXT || tok.kind == XML_CDATA)) xlsx_append_xml_tok(&si_buf, a, &tok);
    }
    xml_buf_free(&si_buf);
}

static Str xlsx_normalize_sheet_path(Arena *a, Str target) {
    if (target.len <= 0) return STR_EMPTY;
    if (target.data[0] == '/') return str_slice(target, 1, target.len);
    if (str_starts_with(target, STR("./"))) target = str_slice(target, XLSX_GROW_MUL, target.len);
    return str_starts_with_nocase(target, STR("xl/")) ? target : str_fmt(a, "xl/%.*s", (i32)target.len, target.cdata);
}

static i32 xlsx_discover_sheets(const ZipArchive *za, Arena *a, XlsxSheetRef *out_sheets, i32 max_sheets) {
    XlsxRel *rels = arena_push(a, XlsxRel, XLSX_MAX_RELS);
    i32 rel_count = 0;
    Str xml = STR_EMPTY;
    XmlTok tok;
    if (xlsx_zip_extract_part(za, STR("xl/_rels/workbook.xml.rels"), a, &xml) && xml.len > 0) {
        XmlReader xr = xml_reader_from_str(xml);
        while (xml_next(&xr, &tok) && rel_count < XLSX_MAX_RELS) {
            if ((tok.kind != XML_OPEN_TAG && tok.kind != XML_SELF_CLOSE_TAG) ||
                !str_eq(tok.name, STR("Relationship"))) continue;
            Str id = STR_EMPTY;
            Str tgt = STR_EMPTY;
            xlsx_read_pair_attrs(&xr, a, STR("Id"), &id, STR("Target"), &tgt);
            if (id.len > 0 && tgt.len > 0) {
                rels[rel_count].id = id;
                rels[rel_count++].target = tgt;
            }
        }
    }
    i32 count = 0;
    if (xlsx_zip_extract_part(za, STR("xl/workbook.xml"), a, &xml) && xml.len > 0) {
        XmlReader xr = xml_reader_from_str(xml);
        while (xml_next(&xr, &tok) && count < max_sheets) {
            if ((tok.kind != XML_OPEN_TAG && tok.kind != XML_SELF_CLOSE_TAG) || !str_eq(tok.name, STR("sheet"))) continue;
            Str sname = STR_EMPTY;
            Str rid = STR_EMPTY;
            xlsx_read_pair_attrs(&xr, a, STR("name"), &sname, STR("id"), &rid);
            Str path = STR_EMPTY;
            for (i32 r = 0; r < rel_count; ++r) {
                if (str_eq(rels[r].id, rid)) {
                    path = xlsx_normalize_sheet_path(a, rels[r].target);
                    break;
                }
            }
            if (path.len == 0) path = str_fmt(a, "xl/worksheets/sheet%d.xml", count + 1);
            if (!zip_find(za, path)) continue;
            out_sheets[count].name = (sname.len > 0) ? sname : str_fmt(a, "Sheet%d", count + 1);
            out_sheets[count++].path = path;
        }
    }
    if (count == 0 && zip_find(za, STR("xl/worksheets/sheet1.xml"))) {
        out_sheets[0].name = STR("Sheet1");
        out_sheets[0].path = STR("xl/worksheets/sheet1.xml");
        count = 1;
    }
    return count;
}

static Str xlsx_resolve_cell_value(Arena *a, const XlsxStrList *ss, Str cell_type, b32 got_is,
                                   const XmlBuf *val_buf, const XmlBuf *fml_buf) {
    if (str_eq(cell_type, STR("inlineStr")) || got_is) return (val_buf->len > 0) ? str_clone(a, xlsx_xbuf_str(val_buf)) : STR_EMPTY;
    if (str_eq(cell_type, STR("s"))) {
        i64 idx = IDX_NONE;
        if (val_buf->len > 0 && str_parse_i64(xlsx_xbuf_str(val_buf), &idx) && idx >= 0 && idx < (i64)ss->count) {
            return ss->items[idx];
        }
        return (fml_buf->len > 0) ? xlsx_make_formula_display(a, xlsx_xbuf_str(fml_buf), 0) : STR_EMPTY;
    }
    if (str_eq(cell_type, STR("b"))) {
        Str vb = str_trim(xlsx_xbuf_str(val_buf));
        if (str_eq(vb, STR("1")) || str_eq_nocase(vb, STR("true"))) return STR("TRUE");
        return (vb.len > 0) ? STR("FALSE") : STR_EMPTY;
    }
    if (val_buf->len > 0) return str_clone(a, xlsx_xbuf_str(val_buf));
    return (fml_buf->len > 0) ? xlsx_make_formula_display(a, xlsx_xbuf_str(fml_buf), 0) : STR_EMPTY;
}

static b32 xlsx_parse_worksheet(const ZipArchive *za, Str part_path, const XlsxStrList *ss,
                                const XlsxStyleTable *stbl, NoteSheetStyles *sh_st,
                                Arena *a, i32 max_rows, XmlBuf *csv_out) {
    ArenaTemp ws_tmp = arena_temp_begin(a);
    Str xml = STR_EMPTY;
    if (!xlsx_zip_extract_part(za, part_path, a, &xml)) {
        arena_temp_end(ws_tmp);
        return 0;
    }
    XlsxRowEmit re = { arena_push(a, Str, XLSX_MAX_COLS),
                       sh_st ? arena_push(a, u16, XLSX_MAX_COLS) : 0,
                       arena_temp_begin(a), 0, 0, 0, 0, 0, 0u, 0 };
    XmlReader xr = xml_reader_from_str(xml);
    XmlTok tok, at;
    XmlBuf val = {0}, fml = {0};
    b32 in_row = 0, in_cell = 0, got_is = 0;
    u32 sub = XLSX_SUB_NONE;
    i64 cur_row = 0, row_num = 0;
    i32 next_col = 0, cell_col = 0, cell_xf = IDX_NONE;
    Str cell_type = STR_EMPTY;
    NoteCellStyle cs;
    while (xml_next(&xr, &tok)) {
        if (tok.kind == XML_OPEN_TAG || tok.kind == XML_SELF_CLOSE_TAG) {
            if (!in_row && str_eq(tok.name, STR("col"))) {
                xlsx_parse_col_tag(&xr, stbl, sh_st);
            } else if (str_eq(tok.name, STR("row"))) {
                row_num = cur_row + 1;
                i64 rxf = IDX_NONE;
                b32 cfmt = 0;
                while (xlsx_next_attr(&xr, &at)) {
                    i64 rn = 0;
                    if (str_eq(at.name, STR("r")) && str_parse_i64(at.value, &rn) && rn > cur_row) row_num = rn;
                    else if (str_eq(at.name, STR("s"))) (void)str_parse_i64(at.value, &rxf);
                    else if (str_eq(at.name, STR("customFormat")) && !shs_xlsx_attr_is_false(at.value)) cfmt = 1;
                }
                if (sh_st && stbl && cfmt && rxf >= 0 && xlsx_style_find_xf(stbl, (i32)rxf, &cs)) {
                    re.row_sid = note_sheet_styles_intern(sh_st, cs);
                }
                if (tok.kind == XML_SELF_CLOSE_TAG) {
                    xlsx_add_empty(&re.pending_empty, row_num - cur_row - 1);
                    cur_row = row_num;
                    if (xlsx_row_finish(&re, csv_out, sh_st, a, 1, max_rows)) break;
                } else {
                    in_row = 1;
                    next_col = 0;
                }
            } else if (in_row && str_eq(tok.name, STR("c"))) {
                cell_col = next_col;
                cell_type = STR_EMPTY;
                cell_xf = IDX_NONE;
                while (xlsx_next_attr(&xr, &at)) {
                    i32 pc = 0;
                    i64 sx = IDX_NONE;
                    if (str_eq(at.name, STR("r")) && xlsx_parse_cell_ref(at.value, &pc) && pc >= 0) cell_col = pc;
                    else if (str_eq(at.name, STR("t"))) cell_type = at.value;
                    else if (str_eq(at.name, STR("s")) && str_parse_i64(at.value, &sx) && sx >= 0) cell_xf = (i32)sx;
                }
                if (tok.kind == XML_SELF_CLOSE_TAG) {
                    if (sh_st && stbl && cell_xf >= 0 && xlsx_style_find_xf(stbl, cell_xf, &cs)) {
                        shs_record_cell_style(sh_st, &cs, cell_col, 1, 0, re.cell_sids, XLSX_MAX_COLS, &re.style_max_col, &re.max_col);
                    }
                    next_col = cell_col + 1;
                } else {
                    in_cell = 1;
                    got_is = 0;
                    sub = XLSX_SUB_NONE;
                    val.len = 0;
                    fml.len = 0;
                }
            } else if (in_cell && tok.kind == XML_OPEN_TAG) {
                if (str_eq(tok.name, STR("v")) && !got_is) sub = XLSX_SUB_V;
                else if (str_eq(tok.name, STR("f"))) sub = XLSX_SUB_F;
                else if (str_eq(tok.name, STR("is"))) {
                    sub = XLSX_SUB_IS;
                    got_is = 1;
                    val.len = 0;
                } else if (sub == XLSX_SUB_IS && str_eq(tok.name, STR("t"))) sub = XLSX_SUB_T;
            }
        } else if (tok.kind == XML_CLOSE_TAG) {
            if (in_cell && str_eq(tok.name, STR("c"))) {
                Str cv = xlsx_resolve_cell_value(a, ss, cell_type, got_is, &val, &fml);
                if (cell_col >= 0 && cell_col < XLSX_MAX_COLS && cv.len > 0) {
                    re.cells[cell_col] = cv;
                    re.has_text = 1;
                    if (cell_col + 1 > re.max_col) re.max_col = cell_col + 1;
                }
                if (sh_st && stbl && cell_xf >= 0 && xlsx_style_find_xf(stbl, cell_xf, &cs)) {
                    shs_record_cell_style(sh_st, &cs, cell_col, 1, cv.len > 0, re.cell_sids, XLSX_MAX_COLS, &re.style_max_col, &re.max_col);
                }
                next_col = cell_col + 1;
                in_cell = 0;
                sub = XLSX_SUB_NONE;
            } else if (in_cell) {
                if (str_eq(tok.name, STR("t")) && sub == XLSX_SUB_T) sub = XLSX_SUB_IS;
                else if (str_eq(tok.name, STR("v")) || str_eq(tok.name, STR("f")) || str_eq(tok.name, STR("is"))) sub = XLSX_SUB_NONE;
            } else if (in_row && str_eq(tok.name, STR("row"))) {
                xlsx_add_empty(&re.pending_empty, row_num - cur_row - 1);
                cur_row = row_num;
                in_row = 0;
                if (xlsx_row_finish(&re, csv_out, sh_st, a, 1, max_rows)) break;
            }
        } else if (in_cell && (tok.kind == XML_TEXT || tok.kind == XML_CDATA)) {
            XmlBuf *dst = (sub == XLSX_SUB_V || sub == XLSX_SUB_T) ? &val : ((sub == XLSX_SUB_F) ? &fml : 0);
            if (dst) xlsx_append_xml_tok(dst, a, &tok);
        }
    }
    xml_buf_free(&val);
    xml_buf_free(&fml);
    arena_temp_end(ws_tmp);
    return 1;
}

/* ---- ODS Import ---- */

static void ods_commit_cell(Arena *a, const XmlBuf *ctxt, Str office_val, Str cell_fml, Str cell_style,
                            const OdsStyleTable *stbl, NoteSheetStyles *sh_st,
                            i32 cell_rep, i32 *io_col, XlsxRowEmit *re) {
    Str val = STR_EMPTY;
    if (ctxt && ctxt->len > 0) val = str_clone(a, xlsx_xbuf_str(ctxt));
    else if (office_val.len > 0) val = xml_unescape(a, office_val);
    else if (cell_fml.len > 0) val = xlsx_make_formula_display(a, xml_unescape(a, cell_fml), 1);
    if (val.len > 0) {
        i32 end_c = i32_min(XLSX_MAX_COLS, *io_col + cell_rep);
        for (i32 k = *io_col; k < end_c; ++k) re->cells[k] = val;
        re->has_text = 1;
        if (end_c > re->max_col) re->max_col = end_c;
    }
    NoteCellStyle cs;
    if (sh_st && stbl && cell_style.len > 0 && ods_style_find_cell(stbl, cell_style, &cs)) {
        shs_record_cell_style(sh_st, &cs, *io_col, cell_rep, val.len > 0, re->cell_sids,
                              XLSX_MAX_COLS, &re->style_max_col, &re->max_col);
    }
    *io_col = i32_min(XLSX_MAX_COLS, *io_col + cell_rep);
}

static b32 ods_parse_content_xml(Str xml, Arena *a, OdsParseOut *out) {
    ArenaTemp row_sc = scratch_begin(&a, 1);
    Arena *row_a = row_sc.arena;
    XlsxRowEmit re = { arena_push(row_a, Str, XLSX_MAX_COLS),
                       out->sheets ? arena_push(row_a, u16, XLSX_MAX_COLS) : 0,
                       arena_temp_begin(row_a), 0, 0, 0, 0, 0, 0u, 0 };
    XmlReader xr = xml_reader_from_str(xml);
    XmlTok tok, at;
    XmlBuf csv = {0}, ctxt = {0};
    NoteSheetStyles *sh_st = 0;
    i32 tbl_depth = 0, row_rep = 1, col_idx = 0, col_def_idx = 0, cell_rep = 1;
    b32 in_row = 0, in_cell = 0, in_p = 0, had_p = 0, stop_rows = 0;
    Str sheet_name = STR_EMPTY, office_val = STR_EMPTY, cell_fml = STR_EMPTY, cell_st = STR_EMPTY;
    while (xml_next(&xr, &tok)) {
        b32 is_tbl = str_eq(tok.ns, STR("table"));
        b32 is_txt = str_eq(tok.ns, STR("text"));
        b32 is_cell = is_tbl && (str_eq(tok.name, STR("table-cell")) || str_eq(tok.name, STR("covered-table-cell")));
        if (tok.kind == XML_OPEN_TAG || tok.kind == XML_SELF_CLOSE_TAG) {
            if (is_tbl && str_eq(tok.name, STR("table"))) {
                if (tok.kind != XML_OPEN_TAG || ++tbl_depth != 1) continue;
                note_sheet_styles_free(sh_st);
                sh_st = out->sheets ? note_sheet_styles_new() : 0;
                sheet_name = STR_EMPTY;
                csv.len = 0;
                col_def_idx = 0;
                re.pending_empty = 0;
                re.csv_row = 0;
                re.emitted = 0;
                in_row = 0;
                in_cell = 0;
                in_p = 0;
                had_p = 0;
                if (re.max_col > 0) mem_zero(re.cells, (usize)re.max_col * sizeof(Str));
                if (re.cell_sids && re.style_max_col > 0) mem_zero(re.cell_sids, (usize)re.style_max_col * sizeof(u16));
                re.max_col = 0;
                re.style_max_col = 0;
                re.has_text = 0;
                re.row_sid = 0u;
                arena_temp_end(re.rtmp);
                re.rtmp = arena_temp_begin(row_a);
                stop_rows = 0;
                while (xlsx_next_attr(&xr, &at)) {
                    if (str_eq(at.name, STR("name"))) sheet_name = xml_unescape(a, at.value);
                }
            } else if (tbl_depth == 1 && !stop_rows && is_tbl && str_eq(tok.name, STR("table-column"))) {
                ods_parse_col_tag(&xr, out->styles, sh_st, ODS_MAX_COL_REPEAT, XLSX_MAX_COLS, &col_def_idx);
            } else if (tbl_depth == 1 && !stop_rows && is_tbl && str_eq(tok.name, STR("table-row"))) {
                row_rep = 1;
                Str row_def_st = STR_EMPTY;
                while (xlsx_next_attr(&xr, &at)) {
                    if (str_eq(at.name, STR("number-rows-repeated"))) row_rep = xlsx_parse_rep(at.value, ODS_MAX_ROW_REPEAT);
                    else if (str_eq(at.name, STR("default-cell-style-name"))) row_def_st = at.value;
                }
                NoteCellStyle rcs;
                if (sh_st && out->styles && row_def_st.len > 0 && ods_style_find_cell(out->styles, row_def_st, &rcs)) {
                    re.row_sid = note_sheet_styles_intern(sh_st, rcs);
                }
                if (tok.kind == XML_SELF_CLOSE_TAG) {
                    if (xlsx_row_finish(&re, &csv, sh_st, row_a, row_rep, out->max_rows)) stop_rows = 1;
                } else {
                    in_row = 1;
                    col_idx = 0;
                }
            } else if (in_row && is_cell) {
                cell_rep = 1;
                office_val = STR_EMPTY;
                cell_fml = STR_EMPTY;
                cell_st = STR_EMPTY;
                while (xlsx_next_attr(&xr, &at)) {
                    if (str_eq(at.name, STR("number-columns-repeated"))) cell_rep = xlsx_parse_rep(at.value, ODS_MAX_COL_REPEAT);
                    else if (str_eq(at.ns, STR("office")) && str_eq(at.name, STR("value"))) office_val = at.value;
                    else if (office_val.len == 0 && str_eq(at.ns, STR("office")) &&
                             (str_eq(at.name, STR("boolean-value")) || str_eq(at.name, STR("date-value")))) office_val = at.value;
                    else if (str_eq(at.name, STR("formula"))) cell_fml = at.value;
                    else if (str_eq(at.name, STR("style-name"))) cell_st = at.value;
                }
                if (tok.kind == XML_SELF_CLOSE_TAG) {
                    ods_commit_cell(row_a, 0, office_val, cell_fml, cell_st, out->styles, sh_st, cell_rep, &col_idx, &re);
                } else {
                    in_cell = 1;
                    in_p = 0;
                    had_p = 0;
                    ctxt.len = 0;
                }
            } else if (in_cell && is_txt) {
                if (str_eq(tok.name, STR("p"))) {
                    if (had_p) xlsx_xbuf_char(&ctxt, '\n');
                    had_p = 1;
                    in_p = (tok.kind == XML_OPEN_TAG);
                } else if (in_p && str_eq(tok.name, STR("s"))) {
                    i32 srep = 1;
                    while (xlsx_next_attr(&xr, &at)) {
                        if (str_eq(at.name, STR("c"))) srep = xlsx_parse_rep(at.value, ODS_MAX_SPACE_REPEAT);
                    }
                    for (i32 k = 0; k < srep; ++k) xlsx_xbuf_char(&ctxt, ' ');
                } else if (in_p && str_eq(tok.name, STR("tab"))) xlsx_xbuf_char(&ctxt, '\t');
                else if (in_p && str_eq(tok.name, STR("line-break"))) xlsx_xbuf_char(&ctxt, '\n');
            }
        } else if (tok.kind == XML_CLOSE_TAG) {
            if (in_p && is_txt && str_eq(tok.name, STR("p"))) in_p = 0;
            else if (in_cell && is_cell) {
                ods_commit_cell(row_a, &ctxt, office_val, cell_fml, cell_st, out->styles, sh_st, cell_rep, &col_idx, &re);
                in_cell = 0;
                in_p = 0;
            } else if (in_row && is_tbl && str_eq(tok.name, STR("table-row"))) {
                in_row = 0;
                if (xlsx_row_finish(&re, &csv, sh_st, row_a, row_rep, out->max_rows)) stop_rows = 1;
            } else if (is_tbl && str_eq(tok.name, STR("table"))) {
                if (tbl_depth == 1 && out->sheet_count < NOTE_SHEET_MAX_COUNT) {
                    Str sn = (sheet_name.len > 0) ? sheet_name : str_fmt(a, "Sheet%d", out->sheet_count + 1);
                    if (out->sheets) {
                        note_sheet_book_add(out->sheets, sn, csv.data, csv.len);
                        shs_attach_sheet_styles(out->sheets, sh_st);
                        sh_st = 0;
                    }
                    if (out->doc && out->sheet_count == 0) doc_set_text_mem(out->doc, xlsx_xbuf_str(&csv));
                    if (out->preview_names) out->preview_names[out->sheet_count] = sn;
                    if (out->preview_csv && out->sheet_count == 0) xml_buf_append_raw(out->preview_csv, xlsx_xbuf_str(&csv));
                    out->sheet_count++;
                }
                if (tbl_depth == 1) {
                    in_row = 0;
                    in_cell = 0;
                    in_p = 0;
                    had_p = 0;
                    if (re.max_col > 0) mem_zero(re.cells, (usize)re.max_col * sizeof(Str));
                    if (re.cell_sids && re.style_max_col > 0) mem_zero(re.cell_sids, (usize)re.style_max_col * sizeof(u16));
                    re.max_col = 0;
                    re.style_max_col = 0;
                    re.has_text = 0;
                    re.row_sid = 0u;
                    arena_temp_end(re.rtmp);
                    re.rtmp = arena_temp_begin(row_a);
                    note_sheet_styles_free(sh_st);
                    sh_st = 0;
                }
                if (tbl_depth > 0) tbl_depth--;
            }
        } else if (in_p && (tok.kind == XML_TEXT || tok.kind == XML_CDATA)) {
            xlsx_append_xml_tok(&ctxt, row_a, &tok);
        }
    }
    note_sheet_styles_free(sh_st);
    xml_buf_free(&csv);
    xml_buf_free(&ctxt);
    scratch_end(row_sc);
    return out->sheet_count > 0;
}

static i32 codec_sheet_decode_zip(const ZipArchive *za, Arena *a, b32 is_ods, i32 max_rows,
                                  NoteSheetBook **sheets, NoteDoc *doc, Str *out_names,
                                  XmlBuf *out_csv0, const char **out_err) {
    if (!is_ods) {
        XlsxSheetRef *refs = arena_push(a, XlsxSheetRef, NOTE_SHEET_MAX_COUNT);
        i32 sc = xlsx_discover_sheets(za, a, refs, NOTE_SHEET_MAX_COUNT);
        if (sc <= 0) {
            if (out_err) *out_err = "XLSX workbook contains no worksheets";
            return 0;
        }
        XlsxStrList ss;
        xlsx_parse_shared_strings(za, a, &ss);
        XlsxStyleTable stbl = {0};
        if (sheets) {
            Str sxml = STR_EMPTY, txml = STR_EMPTY;
            (void)xlsx_zip_extract_part(za, STR("xl/theme/theme1.xml"), a, &txml);
            if (xlsx_zip_extract_part(za, STR("xl/styles.xml"), a, &sxml)) {
                xlsx_parse_styles_xml(&stbl, sxml, txml, a);
            }
        }
        XmlBuf csv = {0};
        i32 parse_n = (max_rows > 0) ? 1 : sc;
        for (i32 i = 0; i < sc; ++i) {
            if (out_names) out_names[i] = refs[i].name;
            if (i >= parse_n) continue;
            csv.len = 0;
            NoteSheetStyles *sh_st = sheets ? note_sheet_styles_new() : 0;
            xlsx_parse_worksheet(za, refs[i].path, &ss, &stbl, sh_st, a, max_rows, &csv);
            if (sheets) {
                note_sheet_book_add(sheets, refs[i].name, csv.data, csv.len);
                shs_attach_sheet_styles(sheets, sh_st);
            } else {
                note_sheet_styles_free(sh_st);
            }
            if (doc && i == 0) doc_set_text_mem(doc, xlsx_xbuf_str(&csv));
            if (out_csv0 && i == 0) xml_buf_append_raw(out_csv0, xlsx_xbuf_str(&csv));
        }
        xml_buf_free(&csv);
        xlsx_style_table_free(&stbl);
        os_mem_free(ss.items);
        return sc;
    }
    Str xml = STR_EMPTY;
    if (!xlsx_zip_extract_part(za, STR("content.xml"), a, &xml) || xml.len <= 0) {
        if (out_err) *out_err = "Missing ODS content.xml";
        return 0;
    }
    OdsStyleTable ostbl = {0};
    if (sheets) {
        Str sxml = STR_EMPTY;
        if (xlsx_zip_extract_part(za, STR("styles.xml"), a, &sxml)) ods_parse_styles_xml(&ostbl, sxml, a);
        ods_parse_styles_xml(&ostbl, xml, a);
        ods_resolve_style_parents(&ostbl);
    }
    OdsParseOut pout = { sheets, doc, out_csv0, out_names, &ostbl, max_rows, 0 };
    b32 ok = ods_parse_content_xml(xml, a, &pout);
    ods_style_table_free(&ostbl);
    if (!ok) {
        if (out_err) *out_err = "ODS workbook contains no sheets";
        return 0;
    }
    return pout.sheet_count;
}

static b32 codec_sheet_import_common(NoteCodecImportCtx *ctx, b32 is_ods) {
    if (!ctx || !ctx->doc || ctx->raw_bytes.len <= 0) return 0;
    ArenaTemp loc_tmp = ctx->scratch ? (ArenaTemp){0} : scratch_begin(0, 0);
    Arena *a = ctx->scratch ? ctx->scratch : loc_tmp.arena;
    ZipArchive za;
    const char *errmsg = 0;
    i32 sc = zip_open(ctx->raw_bytes.data, ctx->raw_bytes.len, a, &za)
        ? codec_sheet_decode_zip(&za, a, is_ods, 0, ctx->sheets, ctx->doc, 0, 0, &errmsg) : 0;
    if (sc <= 0 && !errmsg) errmsg = is_ods ? "Invalid ODS archive" : "Invalid XLSX archive";
    if (sc <= 0 && errmsg && ctx->err && ctx->err_cap > 0) cstr_copy_cstr(ctx->err, ctx->err_cap, errmsg);
    if (sc > 0) {
        ctx->out_lang = SYN_LANG_CSV;
        ctx->out_view = VIEW_TABLE;
    }
    if (!ctx->scratch) scratch_end(loc_tmp);
    return sc > 0;
}

static b32 codec_xlsx_import(NoteCodecImportCtx *ctx) { return codec_sheet_import_common(ctx, 0); }
static b32 codec_ods_import(NoteCodecImportCtx *ctx) { return codec_sheet_import_common(ctx, 1); }

/* ---- XLSX & ODS Export ---- */
#include "app/note_codec_sheet_emit.h"

/* ---- Probe, Metadata Preview & Registration ---- */

static b32 codec_xlsx_probe(const char *path, Str head_bytes) {
    (void)path;
    return head_bytes.len >= XLSX_ZIP_MAGIC_LEN &&
           mem_eq(head_bytes.data, kCodecZipMagic, (usize)XLSX_ZIP_MAGIC_LEN);
}

static b32 codec_sheet_probe_meta(const char *path, Str head, Str badge, b32 is_ods, NoteCodecMeta *out_meta) {
    (void)head;
    if (!path || !out_meta) return 0;
    NoteCodecFileView fv = {0};
    if (!note_codec_read_bounded_preview_file(path, XLSX_MAX_IMPORT_BYTES, XLSX_MAX_IMPORT_BYTES, &fv)) {
        return 0;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    Arena *a = scratch.arena;
    ZipArchive za;
    XmlBuf summary = {0};
    XmlBuf csv0 = {0};
    b32 ok = 0;
    if (zip_open(fv.bytes.data, fv.bytes.len, a, &za)) {
        Str *names = arena_push(a, Str, NOTE_SHEET_MAX_COUNT);
        i32 sc = codec_sheet_decode_zip(&za, a, is_ods, XLSX_PREVIEW_MAX_ROWS, 0, 0, names, &csv0, 0);
        if (sc > 0) {
            xlsx_xbuf_fmt(&summary, "%d %s: ", sc, (sc == 1) ? "sheet" : "sheets");
            i32 show_n = i32_min(sc, XLSX_PREVIEW_NAMES_MAX);
            for (i32 i = 0; i < show_n; ++i) {
                if (i > 0) xml_buf_append_cstr(&summary, ", ");
                xml_buf_append_raw(&summary, names[i]);
            }
            if (sc > show_n) xlsx_xbuf_fmt(&summary, " (+%d)", sc - show_n);
            xlsx_xbuf_char(&summary, '\n');
            if (csv0.len > 0) xml_buf_append_raw(&summary, xlsx_xbuf_str(&csv0));
            note_codec_format_preview_from_str(badge, xlsx_xbuf_str(&summary), out_meta, 1);
            ok = 1;
        }
    }
    xml_buf_free(&summary);
    xml_buf_free(&csv0);
    scratch_end(scratch);
    note_codec_close_preview_file(&fv);
    return ok;
}

static b32 codec_xlsx_probe_meta(const char *p, Str h, NoteCodecMeta *m) { return codec_sheet_probe_meta(p, h, STR("XLSX"), 0, m); }
static b32 codec_ods_probe_meta(const char *p, Str h, NoteCodecMeta *m) { return codec_sheet_probe_meta(p, h, STR("ODS"), 1, m); }

static void codec_sheet_register(NoteCodecId id, const char *name, const char *short_name, const char *ext,
                                 b32 (*probe_meta_fn)(const char *, Str, NoteCodecMeta *),
                                 b32 (*import_fn)(NoteCodecImportCtx *),
                                 b32 (*export_fn)(const NoteCodecExportCtx *)) {
    NoteFormatCodec c = {
        .id = id, .name = name, .short_name = short_name, .default_ext = ext, .exts = ext,
        .magic = kCodecZipMagic, .magic_len = XLSX_ZIP_MAGIC_LEN,
        .flags = CODEC_F_READ | CODEC_F_WRITE | CODEC_F_CONTAINER | CODEC_F_OPEN_WITH,
        .default_view = VIEW_TABLE, .max_import_bytes = XLSX_MAX_IMPORT_BYTES,
        .probe = codec_xlsx_probe, .probe_meta = probe_meta_fn,
        .import_doc = import_fn, .export_doc = export_fn,
    };
    note_codec_register(&c);
}

static void note_codec_xlsx_register(void) {
    codec_sheet_register(CODEC_ID_XLSX, "Excel Workbook", "XLSX", ".xlsx",
                         codec_xlsx_probe_meta, codec_xlsx_import, codec_xlsx_export);
}

static void note_codec_ods_register(void) {
    codec_sheet_register(CODEC_ID_ODS, "OpenDocument Spreadsheet", "ODS", ".ods",
                         codec_ods_probe_meta, codec_ods_import, codec_ods_export);
}
