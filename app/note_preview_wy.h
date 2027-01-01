#pragma once

/*
 * app/note_preview_wy.h — WYSIWYG-Aware Miniature Renderers for File & Tab Previews (Pure C11).
 *
 * Resolves effective view mode for open tabs and disk files (open tab -> saved viewstate ->
 * [file_prefs] -> extension/codec smart defaults + app->default_wysiwyg) and renders miniature
 * Markdown/Word WYSIWYG, HTML WYSIWYG, Spreadsheet/CSV Grid, or syntax-highlighted Raw views.
 * Included by app/note_preview.h. Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_prose_ir.h"

typedef u8 NotePrevMode;
enum {
    NPREV_MODE_RAW      = 0,
    NPREV_MODE_PROSE_WY = 1,
    NPREV_MODE_HTML_WY  = 2,
    NPREV_MODE_TABLE    = 3,
};

enum {
    NPREV_WY_HTML_SAMPLE   = 24 * 1024,
    NPREV_WY_LINE_CAP      = 512,
    NPREV_WY_TBL_MAX_COLS  = 6,
    NPREV_WY_TBL_CELL_CAP  = 48,
    NPREV_WY_QUOTE_BAR_W   = 2,
    NPREV_WY_QUOTE_INDENT  = 8,
    NPREV_WY_LIST_INDENT   = 10,
    NPREV_WY_CHK_SZ        = 8,
    NPREV_WY_HL_R          = 250,
    NPREV_WY_HL_G          = 204,
    NPREV_WY_HL_B          = 21,
    NPREV_WY_HL_A          = 78,
    NPREV_WY_CODE_BLEND    = 55,
    NPREV_WY_BLEND_DEN     = 100,
    NPREV_WY_ZEBRA_A       = 12,
    NPREV_WY_HDR_BLEND     = 60,
    NPREV_WY_EVAL_CAP      = 64,
    NPREV_WY_DIR_OPEN      = 4,
    NPREV_WY_DIR_CLOSE     = 3,
    NPREV_WY_PAD_SM        = 3,
    NPREV_WY_PAD_MD        = 4,
    NPREV_WY_PAD_LG        = 6,
    NPREV_WY_BULLET_SZ     = 3,
    NPREV_WY_MIN_COL_W     = 20,
    NPREV_WY_CHK_MIN_SZ    = 4,
    NPREV_WY_PIPE_MIN_LEN  = 3,
    NPREV_WY_MIN_BOX_PX    = 4,
};

static inline Color nprev_wy_blend(Color a, Color b, i32 pct_b) {
    i32 pa = NPREV_WY_BLEND_DEN - pct_b;
    return rgba((u8)(((i32)a.r * pa + (i32)b.r * pct_b) / NPREV_WY_BLEND_DEN),
                (u8)(((i32)a.g * pa + (i32)b.g * pct_b) / NPREV_WY_BLEND_DEN),
                (u8)(((i32)a.b * pa + (i32)b.b * pct_b) / NPREV_WY_BLEND_DEN), RGBA_MAX);
}

static inline b32 nprev_wy_ext_is(Str path, const char *ext) {
    isize dot = IDX_NONE;
    for (isize i = path.len - 1; i >= 0; --i) {
        if (path.data[i] == '/' || path.data[i] == '\\') break;
        if (path.data[i] == '.') {
            dot = i;
            break;
        }
    }
    if (dot < 0 || dot + 1 >= path.len) return 0;
    return str_eq_nocase(str_slice(path, dot + 1, path.len), str_from_cstr(ext));
}

static inline NotePrevMode note_prev_resolve_tab_mode(const NoteTab *tab) {
    if (!tab || tab->doc.is_binary || tab->is_diff) return NPREV_MODE_RAW;
    if (tab->view_id == VIEW_WORD || tab->word_mode) return NPREV_MODE_PROSE_WY;
    if (tab->view_id == VIEW_HTML_WYSIWYG ||
        (tab->md_wysiwyg && (tab->lang == SYN_LANG_HTML || tab->codec_id == CODEC_ID_HTML))) {
        return NPREV_MODE_HTML_WY;
    }
    if (tab->view_id == VIEW_MD_HYBRID || (tab->md_wysiwyg && tab->lang == SYN_LANG_MARKDOWN)) {
        return NPREV_MODE_PROSE_WY;
    }
    if (tab->view_id == VIEW_TABLE ||
        (tab->md_wysiwyg && (syn_lang_is_table(tab->lang) || tab->sheets != 0))) {
        return NPREV_MODE_TABLE;
    }
    return NPREV_MODE_RAW;
}

static inline NotePrevMode note_prev_resolve_file_mode(const NoteApp *app, const char *path,
                                                       SynLang *out_lang, const NoteTab **out_open_tab) {
    if (out_open_tab) *out_open_tab = 0;
    SynLang lang = (path && path[0]) ? syn_detect_lang_by_path(str_from_cstr(path), STR_EMPTY) : SYN_LANG_PLAIN;
    if (out_lang) *out_lang = lang;
    if (!app || !path || !path[0]) return NPREV_MODE_RAW;

    /* 1. Live open tab takes highest precedence */
    for (i32 i = 0; i < app->tab_count && app->tabs; ++i) {
        const NoteTab *t = &app->tabs[i];
        if (!t->is_diff && t->path[0] && cstr_eq(t->path, path)) {
            if (out_open_tab) *out_open_tab = t;
            if (out_lang) *out_lang = t->lang;
            return note_prev_resolve_tab_mode(t);
        }
    }

    Str ps = str_from_cstr(path);
    b32 is_word_doc = (nprev_wy_ext_is(ps, "docx") || nprev_wy_ext_is(ps, "odt") ||
                       nprev_wy_ext_is(ps, "doc") || nprev_wy_ext_is(ps, "rtf")) ? 1 : 0;
    b32 is_ebook_doc = (nprev_wy_ext_is(ps, "epub") || nprev_wy_ext_is(ps, "pdf") ||
                        nprev_wy_ext_is(ps, "mobi") || nprev_wy_ext_is(ps, "djvu")) ? 1 : 0;
    b32 is_sheet_doc = (nprev_wy_ext_is(ps, "xlsx") || nprev_wy_ext_is(ps, "ods")) ? 1 : 0;

    /* 2. Saved per-file viewstate (viewstate.ndbin) */
    NoteViewId vs_vid = VIEW_RAW;
    b32 vs_wy = 0;
    b32 vs_word = 0;
    if (note_viewstate_lookup_view(app, path, &vs_vid, &vs_wy, &vs_word)) {
        if (vs_vid == VIEW_WORD || vs_word) return NPREV_MODE_PROSE_WY;
        if (vs_vid == VIEW_HTML_WYSIWYG) return NPREV_MODE_HTML_WY;
        if (vs_vid == VIEW_MD_HYBRID) return NPREV_MODE_PROSE_WY;
        if (vs_vid == VIEW_TABLE) return NPREV_MODE_TABLE;
        if (vs_vid == VIEW_RAW && !vs_wy) return NPREV_MODE_RAW;
    }

    /* 3. Per-file preference override ([file_prefs]) */
    for (i32 i = 0; i < app->file_pref_count; ++i) {
        const NoteFilePref *fp = &app->file_prefs[i];
        if (!cstr_eq(fp->path, path)) continue;
        if ((fp->mask & FPREF_LANG) != 0u) {
            lang = fp->lang;
            if (out_lang) *out_lang = lang;
        }
        if ((fp->mask & FPREF_WYSIWYG) != 0u) {
            if (!fp->md_wysiwyg) return NPREV_MODE_RAW;
            if (lang == SYN_LANG_HTML) return NPREV_MODE_HTML_WY;
            if (syn_lang_is_table(lang) || is_sheet_doc) return NPREV_MODE_TABLE;
            if (lang == SYN_LANG_MARKDOWN || is_word_doc || is_ebook_doc) return NPREV_MODE_PROSE_WY;
        }
        break;
    }

    /* 4. Foreign codecs & smart defaults obeying app->default_wysiwyg */
    if (is_word_doc || is_ebook_doc) return app->default_wysiwyg ? NPREV_MODE_PROSE_WY : NPREV_MODE_RAW;
    if (is_sheet_doc) return app->default_wysiwyg ? NPREV_MODE_TABLE : NPREV_MODE_RAW;
    if (!app->default_wysiwyg) return NPREV_MODE_RAW;
    if (lang == SYN_LANG_MARKDOWN) return NPREV_MODE_PROSE_WY;
    if (lang == SYN_LANG_HTML) return NPREV_MODE_HTML_WY;
    if (lang == SYN_LANG_CSV || lang == SYN_LANG_TSV) return NPREV_MODE_TABLE;
    return NPREV_MODE_RAW;
}

static inline Str note_prev_mode_badge(NotePrevMode mode, const NoteTab *tab) {
    if (mode == NPREV_MODE_PROSE_WY) return (tab && tab->word_mode) ? STR("Word") : STR("WYSIWYG");
    if (mode == NPREV_MODE_HTML_WY) return STR("Preview");
    if (mode == NPREV_MODE_TABLE) return STR("Grid");
    return STR_EMPTY;
}

static inline b32 nprev_wy_is_align_dir(Str line, NoteProseAlign *io_align, b32 *out_pb) {
    if (out_pb) *out_pb = 0;
    Str t = str_trim(line);
    if (t.len < NPREV_WY_DIR_OPEN + NPREV_WY_DIR_CLOSE ||
        !str_starts_with(t, STR("<!--")) || !str_ends_with(t, STR("-->"))) return 0;
    Str in = str_trim(str_slice(t, NPREV_WY_DIR_OPEN, t.len - NPREV_WY_DIR_CLOSE));
    if (str_eq_nocase(in, STR("pagebreak"))) {
        if (out_pb) *out_pb = 1;
        return 1;
    }
    if (str_eq_nocase(in, STR("align:center"))) {
        if (io_align) *io_align = PROSE_ALIGN_CENTER;
        return 1;
    }
    if (str_eq_nocase(in, STR("align:right"))) {
        if (io_align) *io_align = PROSE_ALIGN_RIGHT;
        return 1;
    }
    if (str_eq_nocase(in, STR("align:left")) || str_eq_nocase(in, STR("align:justify"))) {
        if (io_align) *io_align = PROSE_ALIGN_LEFT;
        return 1;
    }
    return 0;
}

static inline i32 nprev_wy_draw_inline_runs(SwCanvas *c, const ThemePalette *th, Str body,
                                            OS_FontStyle base_st, i32 fpx, i32 x0, i32 y,
                                            i32 lh, i32 max_x, Color base_col, TextDeco base_deco) {
    NoteProseInlineIter it;
    note_prose_inline_init(&it, body);
    NoteProseRun run;
    i32 cx = x0;
    Color pill_bg = nprev_wy_blend(th->bg, th->bar_bg, NPREV_WY_CODE_BLEND);
    while (cx < max_x && note_prose_inline_next(&it, &run)) {
        Str txt = (run.kind == RUN_IMAGE && run.text.len == 0) ? STR("[image]") : run.text;
        if (txt.len <= 0) continue;
        OS_FontStyle st = base_st;
        Color col = base_col;
        TextDeco deco = base_deco;
        if (run.kind == RUN_CODE) {
            st = OS_FONT_CODE;
            col = th->syn[SYN_STRING];
            i32 tw = os_text_width(st, fpx, txt);
            draw_rect_fill(c, rect_make(cx, y, tw + NPREV_WY_PAD_MD, i32_max(1, lh - 1)), pill_bg);
            draw_text_deco(c, st, fpx, cx + 2, y, txt, col, deco);
            cx += tw + NPREV_WY_PAD_MD;
            continue;
        }
        if ((run.flags & (PROSE_ST_BOLD | PROSE_ST_ITALIC)) == (PROSE_ST_BOLD | PROSE_ST_ITALIC)) {
            st = OS_FONT_BOLD_ITALIC;
        } else if (run.flags & PROSE_ST_BOLD) {
            st = (base_st == OS_FONT_ITALIC) ? OS_FONT_BOLD_ITALIC : OS_FONT_BOLD;
        } else if (run.flags & PROSE_ST_ITALIC) {
            st = (base_st == OS_FONT_BOLD) ? OS_FONT_BOLD_ITALIC : OS_FONT_ITALIC;
        }
        if (run.flags & PROSE_ST_UNDER) deco |= DECO_UNDERLINE;
        if (run.flags & PROSE_ST_STRIKE) {
            deco |= DECO_STRIKETHROUGH;
            col = th->muted_text;
        }
        if (run.flags & PROSE_ST_LINK) {
            col = th->accent_bg;
            deco |= DECO_UNDERLINE;
        }
        i32 tw = os_text_width(st, fpx, txt);
        if (run.flags & PROSE_ST_HIGHLIGHT) {
            draw_rect_fill(c, rect_make(cx, y, tw, i32_max(1, lh - 1)),
                           rgba(NPREV_WY_HL_R, NPREV_WY_HL_G, NPREV_WY_HL_B, NPREV_WY_HL_A));
        }
        draw_text_deco(c, st, fpx, cx, y, txt, col, deco);
        cx += tw;
    }
    return cx;
}

static inline b32 nprev_wy_draw_prose_line(SwCanvas *c, const ThemePalette *th, Str line,
                                           Rect text_r, i32 ly, i32 fpx, i32 lh,
                                           b32 *io_in_fence, NoteProseAlign *io_align) {
    Str tr = str_trim(line);
    if (tr.len == 0) {
        if (io_align) *io_align = PROSE_ALIGN_LEFT;
        return 1;
    }
    b32 is_pb = 0;
    if (!*io_in_fence && nprev_wy_is_align_dir(line, io_align, &is_pb)) {
        if (is_pb) {
            draw_rect_fill(c, rect_make(text_r.x, ly + lh / 2, text_r.w, 1), th->bar_border);
            return 1;
        }
        return 0; /* Skip align directive line without consuming a visual row */
    }
    if (tr.len >= PROSE_FENCE_MIN && ((tr.data[0] == '`' && tr.data[1] == '`' && tr.data[2] == '`') ||
                                      (tr.data[0] == '~' && tr.data[1] == '~' && tr.data[2] == '~'))) {
        *io_in_fence = !*io_in_fence;
        return 0;
    }
    if (*io_in_fence) {
        Color cbg = nprev_wy_blend(th->bg, th->bar_bg, NPREV_WY_CODE_BLEND);
        draw_rect_fill(c, rect_make(text_r.x, ly, text_r.w, lh), cbg);
        draw_text(c, OS_FONT_CODE, fpx, text_r.x + NPREV_WY_PAD_MD, ly, line, th->syn[SYN_TYPE]);
        return 1;
    }
    /* Horizontal rule */
    if (tr.len >= PROSE_HR_MIN_MARKS && (tr.data[0] == '-' || tr.data[0] == '*' || tr.data[0] == '_')) {
        b32 all_hr = 1;
        for (isize i = 0; i < tr.len; ++i) {
            if (tr.data[i] != tr.data[0] && tr.data[i] != ' ') {
                all_hr = 0;
                break;
            }
        }
        if (all_hr) {
            draw_rect_fill(c, rect_make(text_r.x, ly + lh / 2, text_r.w, 1), th->bar_border);
            return 1;
        }
    }
    /* Heading */
    i32 hlv = 0;
    while (hlv < PROSE_MAX_HEAD_LVL && hlv < tr.len && tr.data[hlv] == '#') hlv++;
    if (hlv > 0 && hlv < tr.len && (tr.data[hlv] == ' ' || tr.data[hlv] == '\t')) {
        Str htxt = str_trim(str_slice(tr, hlv + 1, tr.len));
        Color hcol = (hlv <= 2) ? th->accent_bg : th->text;
        (void)nprev_wy_draw_inline_runs(c, th, htxt, OS_FONT_BOLD, fpx, text_r.x, ly, lh,
                                        text_r.x + text_r.w, hcol, DECO_NONE);
        return 1;
    }
    /* Blockquote */
    if (tr.data[0] == '>') {
        isize qp = 1;
        while (qp < tr.len && (tr.data[qp] == '>' || tr.data[qp] == ' ')) qp++;
        draw_rect_fill(c, rect_make(text_r.x, ly + 1, NPREV_WY_QUOTE_BAR_W, i32_max(1, lh - 2)), th->accent_bg);
        (void)nprev_wy_draw_inline_runs(c, th, str_slice(tr, qp, tr.len), OS_FONT_ITALIC, fpx,
                                        text_r.x + NPREV_WY_QUOTE_INDENT, ly, lh,
                                        text_r.x + text_r.w, th->muted_text, DECO_NONE);
        return 1;
    }
    /* Task checkbox or bullet list */
    if ((tr.data[0] == '-' || tr.data[0] == '*' || tr.data[0] == '+') && tr.len >= 2 && tr.data[1] == ' ') {
        Str rest = str_trim(str_slice(tr, 2, tr.len));
        if (rest.len >= PROSE_CHK_PREFIX && rest.data[0] == '[' && rest.data[2] == ']' &&
            (rest.data[1] == ' ' || rest.data[1] == 'x' || rest.data[1] == 'X') && rest.data[NPREV_WY_PAD_SM] == ' ') {
            b32 chk = (rest.data[1] != ' ') ? 1 : 0;
            i32 bsz = i32_min(NPREV_WY_CHK_SZ, i32_max(NPREV_WY_CHK_MIN_SZ, lh - NPREV_WY_CHK_MIN_SZ));
            Rect br = rect_make(text_r.x + 1, ly + (lh - bsz) / 2, bsz, bsz);
            if (chk) draw_rect_fill(c, br, th->accent_bg);
            draw_rect_outline(c, br, chk ? th->accent_bg : th->muted_text, 1);
            (void)nprev_wy_draw_inline_runs(c, th, str_slice(rest, PROSE_CHK_PREFIX, rest.len), OS_FONT_REGULAR,
                                            fpx, br.x + br.w + NPREV_WY_PAD_MD, ly, lh, text_r.x + text_r.w,
                                            chk ? th->muted_text : th->text, chk ? DECO_STRIKETHROUGH : DECO_NONE);
            return 1;
        }
        draw_rect_fill(c, rect_make(text_r.x + 2, ly + lh / 2 - 1, NPREV_WY_BULLET_SZ, NPREV_WY_BULLET_SZ), th->accent_bg);
        (void)nprev_wy_draw_inline_runs(c, th, rest, OS_FONT_REGULAR, fpx,
                                        text_r.x + NPREV_WY_LIST_INDENT, ly, lh,
                                        text_r.x + text_r.w, th->text, DECO_NONE);
        return 1;
    }
    /* Pipe table row preview */
    if (tr.data[0] == '|' && tr.len >= NPREV_WY_PIPE_MIN_LEN && tr.data[tr.len - 1] == '|') {
        b32 is_sep = 1;
        for (isize i = 0; i < tr.len; ++i) {
            u8 ch = tr.data[i];
            if (ch != '|' && ch != '-' && ch != ':' && ch != ' ') {
                is_sep = 0;
                break;
            }
        }
        if (is_sep) return 0;
    }
    i32 tx = text_r.x;
    if (io_align && (*io_align == PROSE_ALIGN_CENTER || *io_align == PROSE_ALIGN_RIGHT)) {
        i32 tw = os_text_width(OS_FONT_REGULAR, fpx, tr);
        if (tw < text_r.w) {
            tx = (*io_align == PROSE_ALIGN_CENTER) ? (text_r.x + (text_r.w - tw) / 2)
                                                   : (text_r.x + text_r.w - tw);
        }
    }
    (void)nprev_wy_draw_inline_runs(c, th, tr, OS_FONT_REGULAR, fpx, tx, ly, lh,
                                    text_r.x + text_r.w, th->text, DECO_NONE);
    return 1;
}

static inline void note_prev_draw_prose_str(SwCanvas *c, const ThemePalette *th, Str md,
                                            Rect text_r, i32 fpx, i32 lh, i32 max_rows) {
    if (!c || !th || md.len <= 0 || text_r.w <= 0 || text_r.h <= 0) return;
    Str rem = md;
    b32 in_fence = 0;
    NoteProseAlign cur_al = PROSE_ALIGN_LEFT;
    i32 drawn = 0;
    i32 ly = text_r.y;
    canvas_push_clip(c, text_r);
    while (drawn < max_rows && ly < text_r.y + text_r.h) {
        Cut lc = str_cut(rem, '\n');
        Str ln = lc.head;
        if (ln.len > 0 && ln.data[ln.len - 1] == '\r') ln = str_slice(ln, 0, ln.len - 1);
        if (nprev_wy_draw_prose_line(c, th, ln, text_r, ly, fpx, lh, &in_fence, &cur_al)) {
            ly += lh;
            drawn++;
        }
        if (!lc.ok) break;
        rem = lc.tail;
    }
    canvas_pop_clip(c);
}

static inline void note_prev_draw_prose_doc(NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                            const NoteDoc *doc, i64 start_ln,
                                            Rect text_r, i32 fpx, i32 lh, i32 max_rows) {
    if (!app || !c || !th || !doc || text_r.w <= 0 || text_r.h <= 0) return;
    i64 tot = doc_total_lines(doc);
    u8 *lbuf = arena_push_raw(&app->frame, u8, NPREV_WY_LINE_CAP);
    b32 in_fence = 0;
    NoteProseAlign cur_al = PROSE_ALIGN_LEFT;
    i32 drawn = 0;
    i32 ly = text_r.y;
    canvas_push_clip(c, text_r);
    for (i64 ln = start_ln; ln < tot && drawn < max_rows && ly < text_r.y + text_r.h; ++ln) {
        i64 got = doc_read_line(doc, ln, lbuf, NPREV_WY_LINE_CAP, 0, 0);
        if (nprev_wy_draw_prose_line(c, th, str_make(lbuf, (isize)got), text_r, ly, fpx, lh, &in_fence, &cur_al)) {
            ly += lh;
            drawn++;
        }
    }
    canvas_pop_clip(c);
}

static inline i32 nprev_wy_split_csv_row(Str line, u8 delim, Str *out_cells, i32 max_cols) {
    i32 nc = 0;
    isize p = 0;
    while (p <= line.len && nc < max_cols) {
        if (p < line.len && delim == ',' && line.data[p] == '"') {
            isize s0 = ++p;
            while (p < line.len) {
                if (line.data[p] == '"') {
                    if (p + 1 < line.len && line.data[p + 1] == '"') {
                        p += 2;
                        continue;
                    }
                    break;
                }
                p++;
            }
            out_cells[nc++] = str_slice(line, s0, p);
            if (p < line.len && line.data[p] == '"') p++;
            while (p < line.len && line.data[p] != delim) p++;
            if (p < line.len) p++;
            else break;
        } else {
            isize s0 = p;
            while (p < line.len && line.data[p] != delim) p++;
            out_cells[nc++] = str_trim(str_slice(line, s0, p));
            if (p < line.len) p++;
            else break;
        }
    }
    return nc;
}

static inline void note_prev_draw_table_rows(NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                             const NoteDoc *live_doc, u8 delim,
                                             const Str *rows, i32 row_cnt, i64 first_row_idx,
                                             Rect box_r, i32 fpx, i32 lh) {
    if (!app || !c || !th || row_cnt <= 0 || box_r.w <= NPREV_WY_MIN_BOX_PX || box_r.h <= NPREV_WY_MIN_BOX_PX) return;
    i32 max_c = 1;
    Str cells[NPREV_WY_TBL_MAX_COLS];
    for (i32 r = 0; r < row_cnt; ++r) {
        i32 nc = nprev_wy_split_csv_row(rows[r], delim, cells, NPREV_WY_TBL_MAX_COLS);
        if (nc > max_c) max_c = nc;
    }
    i32 cw = i32_max(NPREV_WY_MIN_COL_W, box_r.w / max_c);
    Color hdr_bg = nprev_wy_blend(th->bg, th->bar_bg, NPREV_WY_HDR_BLEND);
    Color zebra = rgba(th->text.r, th->text.g, th->text.b, NPREV_WY_ZEBRA_A);
    canvas_push_clip(c, box_r);
    i32 ly = box_r.y;
    for (i32 r = 0; r < row_cnt && ly < box_r.y + box_r.h; ++r, ly += lh) {
        i64 doc_row = first_row_idx + r;
        b32 is_hdr = (doc_row == 0) ? 1 : 0;
        if (is_hdr) draw_rect_fill(c, rect_make(box_r.x, ly, box_r.w, lh), hdr_bg);
        else if ((r & 1) != 0) draw_rect_fill(c, rect_make(box_r.x, ly, box_r.w, lh), zebra);
        i32 nc = nprev_wy_split_csv_row(rows[r], delim, cells, NPREV_WY_TBL_MAX_COLS);
        OS_FontStyle fst = is_hdr ? OS_FONT_BOLD : OS_FONT_MONO;
        for (i32 ci = 0; ci < max_c; ++ci) {
            i32 cx = box_r.x + ci * cw;
            i32 cell_w = (ci == max_c - 1) ? i32_max(1, box_r.x + box_r.w - cx) : cw;
            if (ci > 0) draw_rect_fill(c, rect_make(cx, ly, 1, lh), th->bar_border);
            if (ci < nc && cells[ci].len > 0) {
                Str val = cells[ci];
                char ev_buf[NPREV_WY_EVAL_CAP];
                if (live_doc && val.len >= 2 && val.data[0] == '=') {
                    Str ev = note_sheet_eval_cell_at_pub(live_doc, delim, val, doc_row, ci, 1,
                                                         ev_buf, (isize)sizeof(ev_buf));
                    if (ev.len > 0) val = ev;
                }
                Rect cr = rect_make(cx + NPREV_WY_PAD_SM, ly, i32_max(1, cell_w - NPREV_WY_PAD_LG), lh);
                canvas_push_clip(c, cr);
                draw_text(c, fst, fpx, cr.x, ly, val, is_hdr ? th->text : th->muted_text);
                canvas_pop_clip(c);
            }
        }
        draw_rect_fill(c, rect_make(box_r.x, ly + lh - 1, box_r.w, 1), th->bar_border);
    }
    canvas_pop_clip(c);
}

static inline void note_prev_draw_table_doc(NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                            const NoteTab *tab, i64 start_ln,
                                            Rect box_r, i32 fpx, i32 lh, i32 max_rows) {
    if (!app || !tab) return;
    i64 tot = doc_total_lines(&tab->doc);
    u8 delim = (tab->lang == SYN_LANG_TSV) ? (u8)'\t' : (u8)',';
    Str *rows = arena_push_raw(&app->frame, Str, (usize)max_rows);
    i32 n = 0;
    for (i32 i = 0; i < max_rows && start_ln + i < tot; ++i) {
        u8 *lb = arena_push_raw(&app->frame, u8, NPREV_WY_LINE_CAP);
        i64 got = doc_read_line(&tab->doc, start_ln + i, lb, NPREV_WY_LINE_CAP, 0, 0);
        rows[n++] = str_make(lb, (isize)got);
    }
    note_prev_draw_table_rows(app, c, th, &tab->doc, delim, rows, n, start_ln, box_r, fpx, lh);
}

static inline void note_prev_draw_table_str(NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                            Str txt, u8 delim, Rect box_r, i32 fpx, i32 lh, i32 max_rows) {
    if (!app || txt.len <= 0) return;
    Str *rows = arena_push_raw(&app->frame, Str, (usize)max_rows);
    i32 n = 0;
    Str rem = txt;
    while (n < max_rows) {
        Cut lc = str_cut(rem, '\n');
        Str ln = lc.head;
        if (ln.len > 0 && ln.data[ln.len - 1] == '\r') ln = str_slice(ln, 0, ln.len - 1);
        if (n == 0 && ln.len > 2 && ln.data[0] == '[' && str_find(ln, STR("]")) > 0) {
            if (!lc.ok) break;
            rem = lc.tail;
            continue;
        }
        rows[n++] = ln;
        if (!lc.ok) break;
        rem = lc.tail;
    }
    note_prev_draw_table_rows(app, c, th, 0, delim, rows, n, 0, box_r, fpx, lh);
}

static inline void note_prev_draw_html_doc(NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                           const NoteDoc *doc, Rect text_r, i32 fpx, i32 lh, i32 max_rows) {
    if (!app || !doc || doc->total_bytes <= 0) return;
    i64 rn = i64_min(doc->total_bytes, (i64)NPREV_WY_HTML_SAMPLE);
    u8 *buf = arena_push_raw(&app->frame, u8, (usize)rn);
    if (!buf) return;
    i64 got = doc_read_bytes(doc, 0, buf, rn);
    Str md = STR_EMPTY;
    if (got > 0 && note_html_to_markdown(&app->frame, str_make(buf, (isize)got), &md) && md.len > 0) {
        note_prev_draw_prose_str(c, th, md, text_r, fpx, lh, max_rows);
    } else {
        note_prev_draw_prose_doc(app, c, th, doc, 0, text_r, fpx, lh, max_rows);
    }
}

static inline void note_prev_draw_html_file(NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                            const char *path, Str fallback_txt,
                                            Rect text_r, i32 fpx, i32 lh, i32 max_rows) {
    if (!app || !path || !path[0]) {
        note_prev_draw_prose_str(c, th, fallback_txt, text_r, fpx, lh, max_rows);
        return;
    }
    u8 *heap_buf = 0;
    isize got = 0;
    OS_FileMap fm = {0};
    const u8 *src_p = 0;
    if (os_fs_mmap_ro(path, &fm) && fm.data && fm.size > 0) {
        src_p = fm.data;
        got = (isize)i64_min(fm.size, (i64)NPREV_WY_HTML_SAMPLE);
    } else if (os_fs_read_file(path, (isize)NPREV_WY_HTML_SAMPLE, &heap_buf, &got) && heap_buf && got > 0) {
        src_p = heap_buf;
    }
    Str md = STR_EMPTY;
    if (src_p && got > 0 && note_html_to_markdown(&app->frame, str_make(src_p, got), &md) && md.len > 0) {
        note_prev_draw_prose_str(c, th, md, text_r, fpx, lh, max_rows);
    } else {
        note_prev_draw_prose_str(c, th, fallback_txt, text_r, fpx, lh, max_rows);
    }
    if (fm.mapped || fm.data) os_fs_munmap(&fm);
    os_mem_free(heap_buf);
}

#ifdef NOTE_PREV_WY_IMPL
b32 note_prev_draw_tab_drag_wy_body(NoteApp *app, SwCanvas *c, const ThemePalette *th,
                                    const NoteTab *tab, Rect body, i32 pad, i32 fpx, i32 lh) {
    if (!app || !c || !th || !tab || tab->doc.is_binary) return 0;
    NotePrevMode pm = note_prev_resolve_tab_mode(tab);
    if (pm == NPREV_MODE_RAW) return 0;
    Rect inner = rect_pad_xy(body, pad, i32_max(2, pad / 2));
    if (inner.w <= NPREV_WY_MIN_BOX_PX || inner.h <= NPREV_WY_MIN_BOX_PX) return 1;
    i32 max_r = i32_max(1, inner.h / i32_max(1, lh));
    i64 start_ln = i64_clamp(0, tab->top_line, i64_max(0, doc_total_lines(&tab->doc) - 1));
    if (pm == NPREV_MODE_HTML_WY) {
        note_prev_draw_html_doc(app, c, th, &tab->doc, inner, fpx, lh, max_r);
    } else if (pm == NPREV_MODE_TABLE) {
        note_prev_draw_table_doc(app, c, th, tab, start_ln, inner, fpx, lh, max_r);
    } else {
        note_prev_draw_prose_doc(app, c, th, &tab->doc, start_ln, inner, fpx, lh, max_r);
    }
    return 1;
}
#endif
