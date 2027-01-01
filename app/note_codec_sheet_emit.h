/* XLSX & ODS Styled Export Emitters (included by app/note_codec_xlsx.h). */
#pragma once

static b32 ods_append_text_paragraphs(XmlBuf *out, Str text) {
    isize start = 0;
    for (isize i = 0; i <= text.len; ++i) {
        if (i < text.len && text.data[i] != '\n') continue;
        isize end = (i > start && text.data[i - 1] == '\r') ? (i - 1) : i;
        if (!xml_buf_append_cstr(out, "<text:p>") || !xml_buf_append_escaped(out, str_slice(text, start, end)) ||
            !xml_buf_append_cstr(out, "</text:p>")) return 0;
        start = i + 1;
    }
    return 1;
}

static b32 codec_sheet_emit_row(const XlsxExportSheet *sh, i32 si, const XlsxExportStyleMap *xf_map,
                                b32 is_ods, i32 row_idx, const Str *cells, i32 col_count, XmlBuf *out) {
    i64 r0 = (i64)(row_idx - 1);
    const NoteSheetStyles *st = sh->styles;
    i32 eff_cols = shs_row_max_styled_col(st, r0, col_count);
    u16 row_sid = shs_get_row_id(st, r0);
    if (!is_ods) {
        u16 row_xf = xlsx_export_style_xf(xf_map, si, row_sid);
        if (eff_cols <= 0 && row_xf == 0u) return 1;
        b32 rok = (row_xf > 0u) ? xlsx_xbuf_fmt(out, "<row r=\"%d\" s=\"%u\" customFormat=\"1\">", row_idx, (u32)row_xf)
                                : xlsx_xbuf_fmt(out, "<row r=\"%d\">", row_idx);
        if (!rok) return 0;
        char ref_buf[XLSX_COL_REF_CAP];
        for (i32 c = 0; c < eff_cols; ++c) {
            Str v = (c < col_count) ? cells[c] : STR_EMPTY;
            u16 sid = st ? note_sheet_styles_get_id(st, r0, c) : 0u;
            u16 xf = xlsx_export_style_xf(xf_map, si, sid);
            if (v.len <= 0 && xf == 0u) continue;
            Str cref = xlsx_format_cell_ref(c, row_idx, ref_buf, (isize)sizeof(ref_buf));
            b32 cok = (xf > 0u) ? xlsx_xbuf_fmt(out, "<c r=\"%.*s\" s=\"%u\"", (i32)cref.len, cref.cdata, (u32)xf)
                                : xlsx_xbuf_fmt(out, "<c r=\"%.*s\"", (i32)cref.len, cref.cdata);
            if (v.len <= 0) cok = cok && xml_buf_append_cstr(out, "/>");
            else if (v.data[0] == '=' && v.len > 1) {
                cok = cok && xml_buf_append_cstr(out, "><f>") &&
                      xml_buf_append_escaped(out, str_slice(v, 1, v.len)) && xml_buf_append_cstr(out, "</f></c>");
            } else if (xlsx_is_numeric_cell(v)) {
                cok = cok && xml_buf_append_cstr(out, "><v>") && xml_buf_append_raw(out, v) && xml_buf_append_cstr(out, "</v></c>");
            } else {
                cok = cok && xml_buf_append_cstr(out, " t=\"inlineStr\"><is><t xml:space=\"preserve\">") &&
                      xml_buf_append_escaped(out, v) && xml_buf_append_cstr(out, "</t></is></c>");
            }
            if (!cok) return 0;
        }
        return xml_buf_append_cstr(out, "</row>");
    }
    b32 rok = (row_sid > 0u)
        ? xlsx_xbuf_fmt(out, "<table:table-row table:default-cell-style-name=\"s%d_ce%u\">", si, (u32)row_sid)
        : xml_buf_append_cstr(out, "<table:table-row>");
    if (!rok) return 0;
    if (eff_cols == 0 && !xml_buf_append_cstr(out, "<table:table-cell/>")) return 0;
    for (i32 c = 0; c < eff_cols; ++c) {
        Str v = (c < col_count) ? cells[c] : STR_EMPTY;
        u16 sid = st ? note_sheet_styles_get_id(st, r0, c) : 0u;
        b32 cok = xml_buf_append_cstr(out, "<table:table-cell") && ods_emit_styled_cell_attrs(out, si, sid);
        if (v.len <= 0) {
            i32 erun = 1;
            while (c + 1 < eff_cols && ((c + 1 >= col_count) || cells[c + 1].len == 0) &&
                   (st ? note_sheet_styles_get_id(st, r0, c + 1) : 0u) == sid) {
                erun++;
                c++;
            }
            cok = cok && ((erun == 1) ? xml_buf_append_cstr(out, "/>")
                : xlsx_xbuf_fmt(out, " table:number-columns-repeated=\"%d\"/>", erun));
        } else if (v.data[0] == '=' && v.len > 1) {
            cok = cok && xml_buf_append_cstr(out, " table:formula=\"of:") &&
                  xml_buf_append_escaped(out, v) && xml_buf_append_cstr(out, "\"/>");
        } else if (xlsx_is_numeric_cell(v)) {
            cok = cok && xml_buf_append_cstr(out, " office:value-type=\"float\" office:value=\"") &&
                  xml_buf_append_raw(out, v) && xml_buf_append_cstr(out, "\"><text:p>") &&
                  xml_buf_append_raw(out, v) && xml_buf_append_cstr(out, "</text:p></table:table-cell>");
        } else {
            cok = cok && xml_buf_append_cstr(out, " office:value-type=\"string\">") &&
                  ods_append_text_paragraphs(out, v) && xml_buf_append_cstr(out, "</table:table-cell>");
        }
        if (!cok) return 0;
    }
    return xml_buf_append_cstr(out, "</table:table-row>");
}

static b32 codec_sheet_emit_xml(const XlsxExportSheet *sh, i32 si, const XlsxExportStyleMap *xf_map,
                                Arena *a, b32 is_ods, XmlBuf *out) {
    b32 ok = is_ods
        ? (xml_buf_append_cstr(out, "<table:table table:name=\"") &&
           xml_buf_append_escaped(out, sh->name) && xml_buf_append_cstr(out, "\">") &&
           ods_emit_table_cols(out, si, sh->styles))
        : (xml_buf_append_cstr(out, kXlsxXmlHdr) &&
           xml_buf_append_cstr(out, "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">") &&
           xlsx_emit_sheet_cols(out, sh->styles) && xml_buf_append_cstr(out, "<sheetData>"));
    if (!ok) return 0;

    Str *cells = arena_push(a, Str, XLSX_MAX_COLS);
    ArenaTemp rtmp = arena_temp_begin(a);
    isize pos = 0;
    i32 row_idx = 0, col_count = 0;
    b32 any_rows = 0;
    while (xlsx_csv_next_row(sh->csv, &pos, a, cells, XLSX_MAX_COLS, &col_count)) {
        row_idx++;
        any_rows = 1;
        while (col_count > 0 && cells[col_count - 1].len == 0) col_count--;
        if (!codec_sheet_emit_row(sh, si, xf_map, is_ods, row_idx, cells, col_count, out)) return 0;
        arena_temp_end(rtmp);
        rtmp = arena_temp_begin(a);
    }
    while (sh->styles && row_idx <= sh->styles->max_styled_row && row_idx < XLSX_MAX_ROWS) {
        row_idx++;
        any_rows = 1;
        if (!codec_sheet_emit_row(sh, si, xf_map, is_ods, row_idx, 0, 0, out)) return 0;
    }
    if (is_ods && !any_rows && !xml_buf_append_cstr(out, "<table:table-row><table:table-cell/></table:table-row>")) return 0;
    return xml_buf_append_cstr(out, is_ods ? "</table:table>" : "</sheetData></worksheet>");
}

static b32 xlsx_write_package(ZipWriter *zw, Arena *a, const XlsxExportSheet *sheets, i32 count, XmlBuf *xb) {
    const NoteSheetStyles **sarr = arena_push(a, const NoteSheetStyles *, count);
    for (i32 i = 0; i < count; ++i) sarr[i] = sheets[i].styles;
    XlsxExportStyleMap *smap = arena_new(a, XlsxExportStyleMap);
    XmlBuf styles_xb = {0};
    b32 ok = xlsx_emit_styles_xml(&styles_xb, a, sarr, count, smap) &&
        xml_buf_append_cstr(xb, kXlsxXmlHdr) && xml_buf_append_cstr(xb,
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>");
    if (ok && smap->has_styles) ok = xml_buf_append_cstr(xb, "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>");
    for (i32 i = 0; ok && i < count; ++i) ok = xlsx_xbuf_fmt(xb, "<Override PartName=\"/xl/worksheets/sheet%d.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>", i + 1);
    ok = ok && xml_buf_append_cstr(xb, "</Types>") && zip_writer_add(zw, STR("[Content_Types].xml"), xlsx_xbuf_str(xb), 1) &&
         zip_writer_add(zw, STR("_rels/.rels"), STR("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
             "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
             "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>"), 1);
    xb->len = 0;
    ok = ok && xml_buf_append_cstr(xb, kXlsxXmlHdr) && xml_buf_append_cstr(xb,
        "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\"><sheets>");
    for (i32 i = 0; ok && i < count; ++i) {
        ok = xml_buf_append_cstr(xb, "<sheet name=\"") && xml_buf_append_escaped(xb, sheets[i].name) &&
             xlsx_xbuf_fmt(xb, "\" sheetId=\"%d\" r:id=\"rId%d\"/>", i + 1, i + 1);
    }
    ok = ok && xml_buf_append_cstr(xb, "</sheets></workbook>") && zip_writer_add(zw, STR("xl/workbook.xml"), xlsx_xbuf_str(xb), 1);
    xb->len = 0;
    ok = ok && xml_buf_append_cstr(xb, kXlsxXmlHdr) && xml_buf_append_cstr(xb, "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">");
    for (i32 i = 0; ok && i < count; ++i) ok = xlsx_xbuf_fmt(xb, "<Relationship Id=\"rId%d\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet%d.xml\"/>", i + 1, i + 1);
    if (ok && smap->has_styles) ok = xlsx_xbuf_fmt(xb, "<Relationship Id=\"rId%d\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>", count + 1);
    ok = ok && xml_buf_append_cstr(xb, "</Relationships>") && zip_writer_add(zw, STR("xl/_rels/workbook.xml.rels"), xlsx_xbuf_str(xb), 1);
    if (ok && smap->has_styles) ok = zip_writer_add(zw, STR("xl/styles.xml"), xlsx_xbuf_str(&styles_xb), 1);
    xml_buf_free(&styles_xb);
    char spath[XLSX_COL_REF_CAP];
    for (i32 i = 0; ok && i < count; ++i) {
        xb->len = 0;
        ArenaTemp stmp = arena_temp_begin(a);
        ok = codec_sheet_emit_xml(&sheets[i], i, smap, a, 0, xb);
        arena_temp_end(stmp);
        isize plen = cstr_fmt(spath, (isize)sizeof(spath), "xl/worksheets/sheet%d.xml", i + 1);
        ok = ok && zip_writer_add(zw, str_make(spath, plen), xlsx_xbuf_str(xb), 1);
    }
    return ok;
}

static b32 ods_write_package(ZipWriter *zw, Arena *a, const XlsxExportSheet *sheets, i32 count, XmlBuf *xb) {
    const NoteSheetStyles **sarr = arena_push(a, const NoteSheetStyles *, count);
    for (i32 i = 0; i < count; ++i) sarr[i] = sheets[i].styles;
    b32 ok = zip_writer_add(zw, STR("mimetype"), STR("application/vnd.oasis.opendocument.spreadsheet"), 0) &&
             zip_writer_add(zw, STR("META-INF/manifest.xml"), STR("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                 "<manifest:manifest xmlns:manifest=\"urn:oasis:names:tc:opendocument:xmlns:manifest:1.0\" manifest:version=\"1.2\">"
                 "<manifest:file-entry manifest:full-path=\"/\" manifest:version=\"1.2\" manifest:media-type=\"application/vnd.oasis.opendocument.spreadsheet\"/>"
                 "<manifest:file-entry manifest:full-path=\"content.xml\" manifest:media-type=\"text/xml\"/></manifest:manifest>"), 1) &&
             xml_buf_append_cstr(xb, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                 "<office:document-content xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\""
                 " xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\" xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\""
                 " xmlns:table=\"urn:oasis:names:tc:opendocument:xmlns:table:1.0\" xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\""
                 " office:version=\"1.2\">") &&
             ods_emit_auto_styles(xb, sarr, count) && xml_buf_append_cstr(xb, "<office:body><office:spreadsheet>");
    for (i32 i = 0; ok && i < count; ++i) {
        ArenaTemp stmp = arena_temp_begin(a);
        ok = codec_sheet_emit_xml(&sheets[i], i, 0, a, 1, xb);
        arena_temp_end(stmp);
    }
    return ok && xml_buf_append_cstr(xb, "</office:spreadsheet></office:body></office:document-content>") &&
           zip_writer_add(zw, STR("content.xml"), xlsx_xbuf_str(xb), 1);
}

static b32 codec_sheet_export_common(const NoteCodecExportCtx *ctx, b32 is_ods) {
    if (!ctx || !ctx->out_bytes || !ctx->out_len) return 0;
    ArenaTemp loc_tmp = ctx->scratch ? (ArenaTemp){0} : scratch_begin(0, 0);
    Arena *a = ctx->scratch ? ctx->scratch : loc_tmp.arena;
    ArenaTemp work = arena_temp_begin(a);
    XlsxExportSheet *sheets = arena_push(a, XlsxExportSheet, NOTE_SHEET_MAX_COUNT);
    u8 *doc_heap = 0;
    i32 count = xlsx_gather_export_sheets(ctx, a, sheets, &doc_heap);
    b32 ok = 0;
    if (count > 0) {
        ZipWriter zw;
        zip_writer_init(&zw);
        XmlBuf xb = {0};
        ok = is_ods ? ods_write_package(&zw, a, sheets, count, &xb)
                    : xlsx_write_package(&zw, a, sheets, count, &xb);
        if (ok) ok = zip_writer_finish(&zw, ctx->out_bytes, ctx->out_len);
        xml_buf_free(&xb);
        zip_writer_free(&zw);
    }
    os_mem_free(doc_heap);
    arena_temp_end(work);
    if (!ctx->scratch) scratch_end(loc_tmp);
    return ok;
}

static b32 codec_xlsx_export(const NoteCodecExportCtx *ctx) { return codec_sheet_export_common(ctx, 0); }
static b32 codec_ods_export(const NoteCodecExportCtx *ctx) { return codec_sheet_export_common(ctx, 1); }
