#pragma once

/*
 * app/note_export_pop.h — Mode-Scoped Export Submenu with Live Compatibility Tooltips (Pure C11).
 *
 * Included by app/note_popovers.c after note_pop_centered_modal_begin and note_menu.h.
 * Inspects the active document to order export formats by relevance and attach
 * concrete, plain-English compatibility/lossiness tooltips on hover.
 * Zero libc/POSIX headers, kit scalar types only, Win64 -Wstack-usage=4096 safe.
 */

enum {
    EXP_OPT_PDF    = 0,
    EXP_OPT_DOCX   = 1,
    EXP_OPT_ODT    = 2,
    EXP_OPT_HTML   = 3,
    EXP_OPT_RTF    = 4,
    EXP_OPT_TXT    = 5,
    EXP_OPT_CSV    = 6,
    EXP_OPT_TSV    = 7,
    EXP_OPT_XLSX   = 8,
    EXP_OPT_ODS    = 9,
    EXP_OPT_COUNT  = 10,

    EXP_POP_MIN_W      = 290,
    EXP_POP_MIN_H      = 140,
    EXP_POP_PAD_MIN    = 10,
    EXP_POP_ROW_MIN_H  = 24,
    EXP_POP_GAP_MIN    = 6,
    EXP_POP_SCAN_BYTES = 65536,
    EXP_POP_MAX_WRITE  = 16 * 1024 * 1024,
    EXP_PIPE_TBL_MIN   = 3,
    EXP_LOSS_MAX_PARTS = 4,
    EXP_LOSS_THREE     = 3,
};

static const f32 EXP_POP_W_DP     = 344.0f;
static const f32 EXP_POP_PAD_DP   = 12.0f;
static const f32 EXP_POP_ROW_H_DP = 28.0f;
static const f32 EXP_POP_GAP_DP   = 6.0f;

typedef struct {
    b32 is_table;
    b32 is_prose;
    b32 is_code;
    b32 has_headings;
    b32 has_styles;
    b32 has_links;
    b32 has_images;
    b32 has_tables;
    b32 multi_sheet;
    b32 has_formulas;
} NoteExpDocStats;

typedef struct {
    i32         opt;
    const char *label;
    const char *ext;
} NoteExpItem;

static void note_tooltip_register(NoteUi *ui, Rect r, Str tip) {
    if (!ui || !ui->app || tip.len <= 0) return;
    note_chrome_set_tooltip(ui, &ui->app->anchors, r, tip, 1);
}

static void note_exp_scan_doc(const NoteApp *app, const NoteTab *tab, NoteExpDocStats *st) {
    mem_zero(st, sizeof(*st));
    if (!tab || tab->is_diff) return;

    st->is_table = (tab->doc_mode == NOTE_MODE_SPREADSHEET || tab->view_id == VIEW_TABLE ||
                    syn_lang_is_table(tab->lang) || tab->sheets != 0) ? 1 : 0;
    st->is_prose = (tab->doc_mode == NOTE_MODE_DOCUMENT || tab->doc_mode == NOTE_MODE_MARKDOWN ||
                    tab->doc_mode == NOTE_MODE_HTML || tab->word_mode ||
                    tab->lang == SYN_LANG_MARKDOWN || tab->lang == SYN_LANG_HTML) ? 1 : 0;
    st->is_code = (!st->is_table && !st->is_prose &&
                   (tab->doc_mode == NOTE_MODE_CODE || syn_lang_is_code(tab->lang))) ? 1 : 0;
    st->multi_sheet = (tab->sheets && tab->sheets->count > 1) ? 1 : 0;
    if (tab->assets && tab->assets->count > 0) st->has_images = 1;
    (void)app;

    if (tab->doc.total_bytes <= 0 || tab->doc.is_binary) return;
    ArenaTemp sc = scratch_begin(0, 0);
    i64 scan_n = i64_min(tab->doc.total_bytes, (i64)EXP_POP_SCAN_BYTES);
    u8 *buf = arena_push_raw(sc.arena, u8, (isize)scan_n);
    i64 got = doc_read_bytes(&tab->doc, 0, buf, scan_n);
    Str s = str_make(buf, (isize)got);

    for (Str rem = s; rem.len > 0;) {
        Cut lc = str_cut(rem, '\n');
        Str ln = lc.head;
        if (ln.len > 0 && ln.data[ln.len - 1] == '\r') ln.len--;
        rem = lc.ok ? lc.tail : STR_EMPTY;
        Str tr = str_trim(ln);
        if (tr.len == 0) continue;

        if (st->is_table) {
            if (tr.data[0] == '=') st->has_formulas = 1;
            for (isize i = 0; i + 1 < tr.len && !st->has_formulas; ++i) {
                if ((tr.data[i] == ',' || tr.data[i] == '\t') && tr.data[i + 1] == '=') {
                    st->has_formulas = 1;
                }
            }
            continue;
        }
        if (tr.data[0] == '#' && tr.len >= 2 && (tr.data[1] == ' ' || tr.data[1] == '#')) {
            st->has_headings = 1;
        }
        if (tr.data[0] == '|' && tr.len >= EXP_PIPE_TBL_MIN && tr.data[tr.len - 1] == '|') {
            st->has_tables = 1;
        }
        if (str_find(tr, STR("![")) >= 0 || str_contains_nocase(tr, STR("<img"))) {
            st->has_images = 1;
        }
        if (str_find(tr, STR("](")) >= 0 || str_contains_nocase(tr, STR("<a "))) {
            st->has_links = 1;
        }
        if (str_find(tr, STR("**")) >= 0 || str_find(tr, STR("__")) >= 0 ||
            str_find(tr, STR("~~")) >= 0 || str_find(tr, STR("==")) >= 0 ||
            str_find(tr, STR("`")) >= 0 || str_contains_nocase(tr, STR("<b")) ||
            str_contains_nocase(tr, STR("<strong")) || str_contains_nocase(tr, STR("<em"))) {
            st->has_styles = 1;
        }
        if (!st->has_styles) {
            for (isize i = 0; i + 2 < tr.len; ++i) {
                if (tr.data[i] == '*' && tr.data[i + 1] != ' ' && tr.data[i + 1] != '*') {
                    st->has_styles = 1;
                    break;
                }
            }
        }
    }
    scratch_end(sc);
}

static i32 note_exp_build_items(const NoteExpDocStats *st, NoteExpItem *out, i32 cap) {
    static const NoteExpItem kTableItems[] = {
        { EXP_OPT_CSV,  "CSV Spreadsheet",          ".csv"  },
        { EXP_OPT_TSV,  "TSV Spreadsheet",          ".tsv"  },
        { EXP_OPT_XLSX, "Excel Workbook",           ".xlsx" },
        { EXP_OPT_ODS,  "OpenDocument Spreadsheet", ".ods"  },
        { EXP_OPT_HTML, "HTML Table",               ".html" },
        { EXP_OPT_PDF,  "PDF Document",             ".pdf"  },
        { EXP_OPT_TXT,  "Plain Text",               ".txt"  },
    };
    static const NoteExpItem kProseItems[] = {
        { EXP_OPT_PDF,  "PDF Document",             ".pdf"  },
        { EXP_OPT_DOCX, "Word Document",            ".docx" },
        { EXP_OPT_ODT,  "OpenDocument Text",        ".odt"  },
        { EXP_OPT_HTML, "HTML Document",            ".html" },
        { EXP_OPT_RTF,  "Rich Text Format",         ".rtf"  },
        { EXP_OPT_TXT,  "Plain Text",               ".txt"  },
    };
    static const NoteExpItem kCodeItems[] = {
        { EXP_OPT_HTML, "HTML Document",            ".html" },
        { EXP_OPT_PDF,  "PDF Document",             ".pdf"  },
        { EXP_OPT_TXT,  "Plain Text",               ".txt"  },
        { EXP_OPT_RTF,  "Rich Text Format",         ".rtf"  },
        { EXP_OPT_DOCX, "Word Document",            ".docx" },
    };
    static const NoteExpItem kPlainItems[] = {
        { EXP_OPT_PDF,  "PDF Document",             ".pdf"  },
        { EXP_OPT_HTML, "HTML Document",            ".html" },
        { EXP_OPT_TXT,  "Plain Text",               ".txt"  },
        { EXP_OPT_DOCX, "Word Document",            ".docx" },
        { EXP_OPT_RTF,  "Rich Text Format",         ".rtf"  },
        { EXP_OPT_CSV,  "CSV Table",                ".csv"  },
    };

    const NoteExpItem *src = kPlainItems;
    i32 n = (i32)countof(kPlainItems);
    if (st->is_table) {
        src = kTableItems;
        n = (i32)countof(kTableItems);
    } else if (st->is_prose) {
        src = kProseItems;
        n = (i32)countof(kProseItems);
    } else if (st->is_code) {
        src = kCodeItems;
        n = (i32)countof(kCodeItems);
    }
    i32 cnt = i32_min(n, cap);
    for (i32 i = 0; i < cnt; ++i) out[i] = src[i];
    return cnt;
}

static Str note_exp_compat_tooltip(const NoteApp *app, Arena *a, i32 opt, const NoteExpDocStats *st) {
    if (opt == EXP_OPT_TXT) {
        if (st->is_table) {
            return note_tr(app, STR("Exports rows as plain separated text without column widths or formatting."));
        }
        if (st->has_headings || st->has_styles || st->has_links || st->has_images) {
            const char *parts[EXP_LOSS_MAX_PARTS] = {0};
            i32 n = 0;
            if (st->has_headings) parts[n++] = "headings";
            if (st->has_styles) parts[n++] = "bold/italic styles";
            if (st->has_links) parts[n++] = "links";
            if (st->has_images) parts[n++] = "images";
            if (n == 1) return str_fmt(a, "Removes %s.", parts[0]);
            if (n == 2) return str_fmt(a, "Removes %s and %s.", parts[0], parts[1]);
            if (n == EXP_LOSS_THREE) return str_fmt(a, "Removes %s, %s, and %s.", parts[0], parts[1], parts[2]);
            return str_fmt(a, "Removes %s, %s, %s, and %s.", parts[0], parts[1], parts[2], parts[EXP_LOSS_THREE]);
        }
        return note_tr(app, STR("Plain unformatted text compatible with any editor."));
    }
    if (opt == EXP_OPT_CSV || opt == EXP_OPT_TSV) {
        if (st->multi_sheet && st->has_formulas) {
            return note_tr(app, STR("Exports the active sheet only. Formulas are saved as their current values."));
        }
        if (st->multi_sheet) {
            return note_tr(app, STR("Exports the active sheet only. Other sheets are not included."));
        }
        if (st->has_formulas) {
            return note_tr(app, STR("Formulas are saved as their current values without column formatting."));
        }
        return note_tr(app, (opt == EXP_OPT_CSV)
                                ? STR("Comma-separated table compatible with spreadsheet and data tools.")
                                : STR("Tab-separated table compatible with spreadsheet and data tools."));
    }
    if (opt == EXP_OPT_XLSX || opt == EXP_OPT_ODS) {
        return note_tr(app, st->multi_sheet
                                ? STR("Preserves all sheets and table cells in a standard spreadsheet file.")
                                : STR("Saves table rows and columns in a standard spreadsheet file."));
    }
    if (opt == EXP_OPT_PDF) {
        if (st->has_images) {
            return note_tr(app, STR("Fixed-page document ready for sharing or printing. Embedded images appear as captions."));
        }
        if (st->is_table) {
            return note_tr(app, STR("Fixed-page document ready for sharing or printing. Wide tables may wrap across pages."));
        }
        return note_tr(app, STR("Fixed-page document ready for sharing or printing."));
    }
    if (opt == EXP_OPT_DOCX || opt == EXP_OPT_ODT) {
        return note_tr(app, st->has_images
                                ? STR("Preserves headings, lists, formatting, and embedded images.")
                                : STR("Preserves headings, lists, and formatting."));
    }
    if (opt == EXP_OPT_HTML) {
        if (st->is_table) return note_tr(app, STR("Standalone web page with a formatted table."));
        return note_tr(app, st->has_images
                                ? STR("Standalone web page preserving headings, formatting, and embedded images.")
                                : STR("Standalone web page preserving headings, lists, and formatting."));
    }
    if (opt == EXP_OPT_RTF) {
        return note_tr(app, st->has_images
                                ? STR("Rich text compatible with word processors. Embedded images are omitted.")
                                : STR("Preserves headings, lists, and inline text styles."));
    }
    return note_tr(app, STR("Export a copy of this document."));
}

/* ---- Direct Export Helpers for CSV / TSV / Plain Text / XLSX / ODS ---- */

extern b32 note_export_build_path(const NoteApp *app, const NoteTab *tab, const char *ext,
                                  char *out_path, isize cap);

static void note_exp_notify_exported(NoteApp *app, i32 tab_idx, const char *out_path, f64 now_sec) {
    Str exp_msg = note_tr_fmt1(app, I18N_KEY_STATUS_EXPORTED, str_from_cstr(out_path));
    note_app_set_status_fmt(app, "%.*s", (i32)exp_msg.len, exp_msg.cdata);
    Str base = note_pop_path_basename(str_from_cstr(out_path));
    Str toast_s = note_tr_fmt1(app, I18N_KEY_STATUS_EXPORTED, base);
    char toast[NOTE_TITLE_CAP];
    cstr_copy(toast, (isize)sizeof(toast), toast_s);
    note_app_show_save_toast(app, tab_idx, toast, now_sec);
}

static void note_exp_strip_md_line(FmtBuf *out, Str line) {
    isize p = 0;
    while (p < line.len && line.data[p] == '#') p++;
    if (p > 0 && p < line.len && line.data[p] == ' ') p++;
    else p = 0;
    while (p < line.len && !out->oom) {
        u8 c = line.data[p];
        if (c == '!' && p + 1 < line.len && line.data[p + 1] == '[') {
            isize rb = str_find(str_slice(line, p + 2, line.len), STR("]("));
            if (rb >= 0) {
                isize close_p = str_find(str_slice(line, p + 2 + rb + 2, line.len), STR(")"));
                if (close_p >= 0) {
                    p = p + 2 + rb + 2 + close_p + 1;
                    continue;
                }
            }
        }
        if (c == '[') {
            isize rb = str_find(str_slice(line, p + 1, line.len), STR("]("));
            if (rb >= 0) {
                isize close_p = str_find(str_slice(line, p + 1 + rb + 2, line.len), STR(")"));
                if (close_p >= 0) {
                    fmt_buf_str(out, str_slice(line, p + 1, p + 1 + rb));
                    p = p + 1 + rb + 2 + close_p + 1;
                    continue;
                }
            }
        }
        if ((c == '*' || c == '_' || c == '~' || c == '=') &&
            p + 1 < line.len && line.data[p + 1] == c) {
            p += 2;
            continue;
        }
        if (c == '*' || c == '`') {
            p++;
            continue;
        }
        fmt_buf_ch(out, c);
        p++;
    }
}

static b32 note_exp_write_delim_or_txt(NoteApp *app, i32 tab_idx, i32 opt, f64 now_sec) {
    if (!app || !app->tabs || tab_idx < 0 || tab_idx >= app->tab_count) return 0;
    NoteTab *tab = &app->tabs[tab_idx];
    if (tab->doc.total_bytes > (i64)EXP_POP_MAX_WRITE) {
        note_app_set_status(app, "File is too large for this export format");
        return 0;
    }

    const char *ext = (opt == EXP_OPT_CSV) ? ".csv" : ((opt == EXP_OPT_TSV) ? ".tsv" : ".txt");
    ArenaTemp sc = scratch_begin(0, 0);
    char *out_path = arena_push_raw(sc.arena, char, PATH_CAP);
    if (!note_export_build_path(app, tab, ext, out_path, PATH_CAP)) {
        note_app_set_status(app, "Export failed: invalid output path");
        scratch_end(sc);
        return 0;
    }

    isize raw_len = (isize)i64_max(0, tab->doc.total_bytes);
    u8 *raw = (raw_len > 0) ? (u8 *)os_mem_alloc((usize)raw_len) : 0;
    if (raw_len > 0 && (!raw || doc_read_bytes(&tab->doc, 0, raw, (i64)raw_len) != (i64)raw_len)) {
        os_mem_free(raw);
        note_app_set_status(app, "Export failed: could not read document");
        scratch_end(sc);
        return 0;
    }
    Str src = raw ? str_make(raw, raw_len) : STR_EMPTY;

    FmtBuf out = {0};
    if (opt == EXP_OPT_TXT) {
        b32 strip_md = (tab->lang == SYN_LANG_MARKDOWN || tab->word_mode) ? 1 : 0;
        if (!strip_md) {
            fmt_buf_str(&out, src);
        } else {
            for (Str rem = src; rem.len > 0 && !out.oom;) {
                Cut lc = str_cut(rem, '\n');
                Str ln = lc.head;
                if (ln.len > 0 && ln.data[ln.len - 1] == '\r') ln.len--;
                rem = lc.ok ? lc.tail : STR_EMPTY;
                note_exp_strip_md_line(&out, ln);
                fmt_buf_ch(&out, '\n');
            }
        }
    } else {
        u8 src_d = (tab->lang == SYN_LANG_TSV) ? '\t' : ',';
        u8 dst_d = (opt == EXP_OPT_TSV) ? '\t' : ',';
        if (src_d == dst_d) {
            fmt_buf_str(&out, src);
        } else {
            isize pos = 0;
            while (pos < src.len && !out.oom) {
                b32 first_col = 1;
                b32 row_done = 0;
                while (!row_done && !out.oom) {
                    if (!first_col) fmt_buf_ch(&out, dst_d);
                    first_col = 0;
                    FmtBuf fld = {0};
                    if (src_d == ',' && pos < src.len && src.data[pos] == '"') {
                        pos++;
                        while (pos < src.len && !fld.oom) {
                            u8 c = src.data[pos++];
                            if (c == '"') {
                                if (pos < src.len && src.data[pos] == '"') {
                                    fmt_buf_ch(&fld, '"');
                                    pos++;
                                } else {
                                    break;
                                }
                            } else {
                                fmt_buf_ch(&fld, c);
                            }
                        }
                        while (pos < src.len && src.data[pos] != ',' && src.data[pos] != '\n' && src.data[pos] != '\r') pos++;
                    } else {
                        while (pos < src.len && src.data[pos] != src_d && src.data[pos] != '\n' && src.data[pos] != '\r' && !fld.oom) {
                            fmt_buf_ch(&fld, src.data[pos++]);
                        }
                    }
                    Str f = (fld.len > 0) ? str_make(fld.data, fld.len) : STR_EMPTY;
                    if (dst_d == ',') {
                        b32 need_q = 0;
                        for (isize k = 0; k < f.len; ++k) {
                            u8 fc = f.data[k];
                            if (fc == ',' || fc == '"' || fc == '\n' || fc == '\r') {
                                need_q = 1;
                                break;
                            }
                        }
                        if (need_q) {
                            fmt_buf_ch(&out, '"');
                            for (isize k = 0; k < f.len; ++k) {
                                if (f.data[k] == '"') fmt_buf_ch(&out, '"');
                                fmt_buf_ch(&out, f.data[k]);
                            }
                            fmt_buf_ch(&out, '"');
                        } else {
                            fmt_buf_str(&out, f);
                        }
                    } else {
                        for (isize k = 0; k < f.len; ++k) {
                            u8 fc = f.data[k];
                            fmt_buf_ch(&out, (fc == '\t' || fc == '\n' || fc == '\r') ? ' ' : fc);
                        }
                    }
                    fmt_buf_free(&fld);
                    if (pos < src.len && src.data[pos] == src_d) {
                        pos++;
                    } else {
                        if (pos < src.len && src.data[pos] == '\r') pos++;
                        if (pos < src.len && src.data[pos] == '\n') {
                            fmt_buf_ch(&out, '\n');
                            pos++;
                        }
                        row_done = 1;
                    }
                }
            }
        }
    }
    os_mem_free(raw);

    b32 wrote = (!out.oom) && os_fs_write_file_atomic(out_path, out.data ? out.data : (const u8 *)"", out.len);
    fmt_buf_free(&out);
    if (!wrote) {
        note_app_set_status_fmt(app, "Export failed: could not write %s", out_path);
        scratch_end(sc);
        return 0;
    }

    note_exp_notify_exported(app, tab_idx, out_path, now_sec);
    scratch_end(sc);
    return 1;
}

static b32 note_exp_write_sheet_codec(NoteApp *app, i32 tab_idx, const char *ext, f64 now_sec) {
    if (!app || !app->tabs || tab_idx < 0 || tab_idx >= app->tab_count) return 0;
    NoteTab *tab = &app->tabs[tab_idx];
    ArenaTemp sc = scratch_begin(0, 0);
    char *out_path = arena_push_raw(sc.arena, char, PATH_CAP);
    char *err = arena_push_raw(sc.arena, char, ERR_CAP);
    err[0] = 0;
    if (!note_export_build_path(app, tab, ext, out_path, PATH_CAP)) {
        note_app_set_status(app, "Export failed: invalid output path");
        scratch_end(sc);
        return 0;
    }

    NoteCodecId orig_cid = tab->codec_id;
    i64 orig_mtime = tab->disk_mtime_sec;
    b32 orig_dirty = tab->doc.dirty;
    u64 orig_saved_gen = tab->doc.saved_gen;
    b32 ok = note_codec_save_tab(app, tab, out_path, err, ERR_CAP);
    tab->codec_id = orig_cid;
    tab->disk_mtime_sec = orig_mtime;
    tab->doc.dirty = orig_dirty;
    tab->doc.saved_gen = orig_saved_gen;

    if (!ok) {
        note_app_set_status_fmt(app, "Export failed%s%s", err[0] ? ": " : "", err[0] ? err : "");
        scratch_end(sc);
        return 0;
    }
    note_exp_notify_exported(app, tab_idx, out_path, now_sec);
    scratch_end(sc);
    return 1;
}

static void note_exp_exec_opt(NoteApp *app, i32 opt, f64 now_sec) {
    if (!app) return;
    i32 tidx = app->active_tab;
    note_app_close_popover(app, 0);
    app->focus = FOCUS_EDITOR;
    if (tidx < 0 || tidx >= app->tab_count || app->tabs[tidx].is_diff) return;

    if (opt == EXP_OPT_PDF) (void)note_app_export_doc(app, tidx, NOTE_EXPORT_PDF, now_sec);
    else if (opt == EXP_OPT_DOCX) (void)note_app_export_doc(app, tidx, NOTE_EXPORT_DOCX, now_sec);
    else if (opt == EXP_OPT_ODT) (void)note_app_export_doc(app, tidx, NOTE_EXPORT_ODT, now_sec);
    else if (opt == EXP_OPT_HTML) (void)note_app_export_doc(app, tidx, NOTE_EXPORT_HTML, now_sec);
    else if (opt == EXP_OPT_RTF) (void)note_app_export_doc(app, tidx, NOTE_EXPORT_RTF, now_sec);
    else if (opt == EXP_OPT_XLSX) (void)note_exp_write_sheet_codec(app, tidx, ".xlsx", now_sec);
    else if (opt == EXP_OPT_ODS) (void)note_exp_write_sheet_codec(app, tidx, ".ods", now_sec);
    else if (opt == EXP_OPT_TXT || opt == EXP_OPT_CSV || opt == EXP_OPT_TSV) {
        (void)note_exp_write_delim_or_txt(app, tidx, opt, now_sec);
    }
}

static b32 note_export_pop_handle_keys(NoteApp *app, const OS_Input *inp, f64 now_sec, b32 *out_redraw) {
    if (!app || !inp || app->popover != POP_EXPORT) return 0;
    NoteTab *tab = note_app_active_tab(app);
    NoteExpDocStats st;
    note_exp_scan_doc(app, tab, &st);
    NoteExpItem items[EXP_OPT_COUNT];
    i32 count = note_exp_build_items(&st, items, EXP_OPT_COUNT);
    if (count <= 0) return 0;

    b32 consumed = 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        i32 nav = note_pop_list_nav_key(app, inp->keys[i].key, count, 0, 0, 0, 0, out_redraw);
        if (nav == POP_NAV_MOVED || nav == POP_NAV_ESCAPE) {
            consumed = 1;
            if (nav == POP_NAV_ESCAPE) break;
        } else if (nav == POP_NAV_COMMIT) {
            i32 pick = (app->pop_kbd_idx >= 0 && app->pop_kbd_idx < count) ? app->pop_kbd_idx : 0;
            note_exp_exec_opt(app, items[pick].opt, now_sec);
            if (out_redraw) *out_redraw = 1;
            return 1;
        }
    }
    return consumed;
}

static void note_draw_export_popover(NoteUi *ui) {
    if (!ui || !ui->app || !ui->f.c || !ui->f.inp) return;
    NoteApp *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    NoteTab *tab = note_app_active_tab(app);
    NoteExpDocStats st;
    note_exp_scan_doc(app, tab, &st);
    NoteExpItem items[EXP_OPT_COUNT];
    i32 count = note_exp_build_items(&st, items, EXP_OPT_COUNT);

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 pad = ui_sc(z, EXP_POP_PAD_DP, EXP_POP_PAD_MIN);
    i32 row_h = ui_sc(z, EXP_POP_ROW_H_DP, EXP_POP_ROW_MIN_H);
    i32 gap = ui_sc(z, EXP_POP_GAP_DP, EXP_POP_GAP_MIN);
    i32 hdr_h = note_pop_hdr_height(z);
    i32 hint_lh = os_font_metrics(OS_FONT_REGULAR, f11).line_height;

    i32 pw = note_pop_fit_dim(z, EXP_POP_W_DP, EXP_POP_MIN_W, c->w - POP_EDGE_PAD);
    i32 want_h = 2 + hdr_h + 1 + pad * 2 + count * row_h + gap + 1 + gap + hint_lh;
    i32 ph = i32_min(i32_max(EXP_POP_MIN_H, want_h), i32_max(EXP_POP_MIN_H, c->h - POP_EDGE_PAD));

    UiFrame puf = {0};
    Rect body = {0};
    if (!note_pop_centered_modal_begin(ui, STR("export_popover"), note_tr(app, STR("Export Document")),
                                       pw, ph, f12, pad, &puf, &body)) {
        return;
    }

    Rect hint_r = rect_cut_bottom(&body, hint_lh);
    (void)rect_cut_bottom(&body, gap);
    draw_rect_fill(c, rect_cut_bottom(&body, 1), th->bar_border);
    (void)rect_cut_bottom(&body, gap);

    i32 clicked_opt = IDX_NONE;
    Str active_hint = note_tr(app, STR("Hover a format to check compatibility with this file."));
    for (i32 i = 0; i < count; ++i) {
        Rect rr = rect_cut_top(&body, row_h);
        if (rr.h <= 0) break;
        b32 is_sel = (app->pop_kbd_idx == i) ? 1 : 0;
        UiBtnResult rres = ui_list_row(&puf, rr, note_tr_cstr(app, items[i].label),
                                       str_from_cstr(items[i].ext), f12, is_sel, puf.allow_input);
        if (rres.hovered || is_sel) {
            Str tip = note_exp_compat_tooltip(app, &app->frame, items[i].opt, &st);
            if (rres.hovered) note_tooltip_register(ui, rr, tip);
            active_hint = tip;
        }
        if (rres.clicked) clicked_opt = items[i].opt;
    }

    Str fit_hint = note_pop_ellipsize(&app->frame, OS_FONT_REGULAR, f11, active_hint, hint_r.w);
    draw_text(c, OS_FONT_REGULAR, f11, hint_r.x, hint_r.y, fit_hint, th->muted_text);

    note_surface_end(c);

    if (clicked_opt >= 0) {
        note_exp_exec_opt(app, clicked_opt, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
}
