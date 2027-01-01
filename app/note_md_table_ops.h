#pragma once

/*
 * app/note_md_table_ops.h — Markdown Table Structural Ops, Sanitized Paste & Keyboard Engine (Pure C11).
 *
 * Included at the bottom of app/note_md_table.h.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe, zero verify-ui violations.
 */

enum {
    MD_TBL_OPS_ROW_PAD = 32,
};

static Str md_tbl_sanitize_paste(Arena *a, Str raw, b32 trim_outer) {
    if (!a || raw.len <= 0) return STR_EMPTY;
    u8 *dst = arena_push_raw(a, u8, raw.len + 1);
    if (!dst) return STR_EMPTY;
    isize n = 0;
    for (isize i = 0; i < raw.len; ++i) {
        u8 b = raw.data[i];
        if (b == '\r') {
            if (i + 1 < raw.len && raw.data[i + 1] == '\n') i++;
            dst[n++] = ' ';
        } else if (b == '\n' || b == '\t' || b < NE_ASCII_CTRL_MAX || b == NE_ASCII_DEL) {
            dst[n++] = ' ';
        } else {
            dst[n++] = b;
        }
    }
    dst[n] = 0;
    Str res = str_make(dst, n);
    return trim_outer ? md_tbl_trim_ws(res) : res;
}

static Str md_tbl_sep_token(MdTblAlign al) {
    if (al == MD_TBL_ALIGN_LEFT) return STR(":---");
    if (al == MD_TBL_ALIGN_CENTER) return STR(":---:");
    if (al == MD_TBL_ALIGN_RIGHT) return STR("---:");
    return STR("---");
}

static const char *md_tbl_align_name(MdTblAlign al) {
    if (al == MD_TBL_ALIGN_LEFT) return "Left";
    if (al == MD_TBL_ALIGN_CENTER) return "Center";
    if (al == MD_TBL_ALIGN_RIGHT) return "Right";
    return "Default";
}

static b32 md_tbl_insert_row(NoteDoc *doc, i64 start_ln, i64 end_ln, i64 cur_row,
                             i32 ncols, f64 now_sec, i64 *out_new_row) {
    if (!doc || start_ln < 0 || end_ln < start_ln + 1 || ncols <= 0) return 0;
    i64 after_ln = (cur_row <= start_ln + 1) ? (start_ln + 1) : i64_min(cur_row, end_ln);
    if (!md_tbl_append_empty_row(doc, after_ln, ncols, now_sec)) return 0;
    if (out_new_row) *out_new_row = after_ln + 1;
    return 1;
}

static b32 md_tbl_delete_row(NoteDoc *doc, i64 start_ln, i64 end_ln, i64 cur_row,
                             f64 now_sec, i64 *out_next_row) {
    if (!doc || start_ln < 0 || cur_row < start_ln + 2 || cur_row > end_ln) return 0;
    i64 ls = 0;
    i64 le = 0;
    i64 lnxt = 0;
    doc_line_bounds(doc, cur_row, &ls, &le, &lnxt);
    i64 del_s = ls;
    i64 del_e = lnxt;
    if (lnxt <= le && cur_row > 0) {
        i64 prev_e = 0;
        doc_line_bounds(doc, cur_row - 1, 0, &prev_e, 0);
        del_s = prev_e;
        del_e = le;
    }
    if (del_e <= del_s) return 0;
    if (!note_tbl_replace_span(doc, del_s, del_e - del_s, 0, 0, now_sec)) return 0;
    if (out_next_row) {
        i64 new_end = end_ln - 1;
        *out_next_row = (cur_row <= new_end) ? cur_row : ((new_end >= start_ln + 2) ? new_end : start_ln);
    }
    return 1;
}

static void md_tbl_push_line_pfx(NoteTblBuf *out, Str line) {
    Str rest = md_tbl_strip_list_prefix(line, 0, 0, 0);
    isize pfx_len = (rest.data && line.data && rest.data > line.data)
                        ? (isize)(rest.data - line.data)
                        : 0;
    if (pfx_len > 0) note_tbl_buf_push(out, line.data, (i64)pfx_len);
}

static b32 md_tbl_rewrite_cols(NoteDoc *doc, i64 start_ln, i64 end_ln, i32 ncols,
                               const MdTblAlign *aligns, i32 ins_col, i32 del_col, f64 now_sec) {
    if (!doc || !aligns || start_ln < 0 || end_ln < start_ln + 1 || ncols <= 0) return 0;
    if (ins_col >= 0 && ncols >= MD_TBL_MAX_COLS) return 0;
    if (del_col >= 0 && (ncols <= 1 || del_col >= ncols)) return 0;

    i64 span_s = 0;
    i64 span_e = 0;
    doc_line_bounds(doc, start_ln, &span_s, 0, 0);
    doc_line_bounds(doc, end_ln, 0, &span_e, 0);
    i64 span_len = span_e - span_s;
    if (span_len <= 0 || span_len > (i64)NOTE_TBL_MAX_BATCH_BYTES) return 0;

    u8 eol_b[NOTE_TBL_EOL_MAX];
    i64 eol_len = note_tbl_eol_bytes(doc->eol, eol_b);
    i64 nrows = end_ln - start_ln + 1;
    NoteTblBuf out = note_tbl_buf_init(span_len + nrows * (i64)MD_TBL_OPS_ROW_PAD);
    ArenaTemp scratch = scratch_begin(0, 0);
    Str *cells = arena_push_raw(scratch.arena, Str, MD_TBL_MAX_COLS);

    for (i64 r = start_ln; r <= end_ln && !out.failed; ++r) {
        ArenaTemp rt = arena_temp_begin(scratch.arena);
        if (r > start_ln) note_tbl_buf_push(&out, eol_b, eol_len);
        Str line = note_tbl_read_line_arena(scratch.arena, doc, r, 0, 0);
        md_tbl_push_line_pfx(&out, line);
        note_tbl_buf_push_byte(&out, '|');
        b32 is_sep = (r == start_ln + 1);
        i32 old_nc = is_sep ? ncols : md_tbl_parse_pipe_row(line, cells, MD_TBL_MAX_COLS);

        if (ins_col >= 0) {
            i32 new_nc = ncols + 1;
            for (i32 c = 0; c < new_nc && !out.failed; ++c) {
                note_tbl_buf_push_byte(&out, ' ');
                if (c == ins_col) {
                    if (is_sep) note_tbl_buf_push_str(&out, STR("---"));
                } else {
                    i32 oc = (c < ins_col) ? c : (c - 1);
                    if (is_sep) {
                        note_tbl_buf_push_str(&out, md_tbl_sep_token(aligns[oc]));
                    } else if (oc < old_nc && cells[oc].len > 0) {
                        note_tbl_buf_push(&out, cells[oc].data, (i64)cells[oc].len);
                    }
                }
                note_tbl_buf_push(&out, (const u8 *)" |", 2);
            }
        } else {
            for (i32 c = 0; c < ncols && !out.failed; ++c) {
                if (c == del_col) continue;
                note_tbl_buf_push_byte(&out, ' ');
                if (is_sep) {
                    note_tbl_buf_push_str(&out, md_tbl_sep_token(aligns[c]));
                } else if (c < old_nc && cells[c].len > 0) {
                    note_tbl_buf_push(&out, cells[c].data, (i64)cells[c].len);
                }
                note_tbl_buf_push(&out, (const u8 *)" |", 2);
            }
        }
        arena_temp_end(rt);
    }

    b32 ok = !out.failed && note_tbl_replace_span(doc, span_s, span_len, out.data, out.len, now_sec);
    note_tbl_buf_free(&out);
    scratch_end(scratch);
    return ok;
}

static b32 md_tbl_insert_col(NoteDoc *doc, i64 start_ln, i64 end_ln, i32 after_col,
                             i32 ncols, const MdTblAlign *aligns, f64 now_sec) {
    i32 ins_col = i32_clamp(0, after_col + 1, ncols);
    return md_tbl_rewrite_cols(doc, start_ln, end_ln, ncols, aligns, ins_col, IDX_NONE, now_sec);
}

static b32 md_tbl_delete_col(NoteDoc *doc, i64 start_ln, i64 end_ln, i32 del_col,
                             i32 ncols, const MdTblAlign *aligns, f64 now_sec) {
    return md_tbl_rewrite_cols(doc, start_ln, end_ln, ncols, aligns, IDX_NONE, del_col, now_sec);
}

static b32 md_tbl_toggle_col_align(NoteDoc *doc, i64 start_ln, i32 col, i32 ncols,
                                   const MdTblAlign *aligns, f64 now_sec, MdTblAlign *out_new_align) {
    if (!doc || !aligns || start_ln < 0 || col < 0 || col >= ncols || ncols > MD_TBL_MAX_COLS) return 0;
    i64 sep_ln = start_ln + 1;
    if (sep_ln >= doc_total_lines(doc)) return 0;
    MdTblAlign cur = aligns[col];
    MdTblAlign next = (cur == MD_TBL_ALIGN_LEFT)
                          ? MD_TBL_ALIGN_CENTER
                          : ((cur == MD_TBL_ALIGN_CENTER) ? MD_TBL_ALIGN_RIGHT : MD_TBL_ALIGN_LEFT);

    ArenaTemp scratch = scratch_begin(0, 0);
    i64 ls = 0;
    i64 le = 0;
    Str line = note_tbl_read_line_arena(scratch.arena, doc, sep_ln, &ls, &le);
    NoteTblBuf out = note_tbl_buf_init((i64)line.len + (i64)MD_TBL_OPS_ROW_PAD);
    md_tbl_push_line_pfx(&out, line);
    note_tbl_buf_push_byte(&out, '|');
    for (i32 c = 0; c < ncols && !out.failed; ++c) {
        note_tbl_buf_push_byte(&out, ' ');
        note_tbl_buf_push_str(&out, md_tbl_sep_token((c == col) ? next : aligns[c]));
        note_tbl_buf_push(&out, (const u8 *)" |", 2);
    }
    b32 ok = !out.failed && note_tbl_replace_span(doc, ls, le - ls, out.data, out.len, now_sec);
    note_tbl_buf_free(&out);
    scratch_end(scratch);
    if (ok && out_new_align) *out_new_align = next;
    return ok;
}

static void md_tbl_handle_edit_keys(NoteApp *app, NoteTab *tab, NoteMdTblEdit *ed,
                                    const OS_Input *inp, i64 start_ln, i64 end_ln,
                                    i32 ncols, f64 now_sec, b32 *out_redraw) {
    for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        if (k == OS_KEY_V && (m & OS_MOD_CTRL) != 0u && (m & (OS_MOD_SHIFT | OS_MOD_ALT)) == 0u) {
            Str clip = os_clipboard_get(&app->frame);
            Str clean = md_tbl_sanitize_paste(&app->frame, clip, 0);
            if (clean.len > 0) (void)textbox_insert(&ed->edit_box, clean.data, clean.len);
            app->caret_blink_epoch = now_sec;
            app->caret_visible = 1;
            *out_redraw = 1;
            return;
        }
    }
    b32 shift = 0;
    NoteTblEditAction act = note_tbl_common_handle_edit_keys(app, &ed->edit_box, inp, now_sec, &shift, out_redraw);
    if (act == NTBL_EDIT_CONTINUE) return;
    if (act == NTBL_EDIT_CANCEL) {
        ed->editing = 0;
        return;
    }
    (void)md_tbl_commit_edit(app, tab, now_sec);
    b32 added = 0;
    if (act == NTBL_EDIT_COMMIT_ENTER) {
        i64 nr = ed->cur_row;
        if (md_tbl_step_row(ed->cur_row, start_ln, end_ln, shift, &nr)) ed->cur_row = nr;
    } else {
        (void)md_tbl_step_tab(tab, ed, start_ln, &end_ln, ncols, shift, now_sec, &added);
    }
    md_tbl_finish_nav(app, tab, ed, added, now_sec, out_redraw);
}

static void md_tbl_handle_keys(NoteApp *app, NoteTab *tab, const OS_Input *inp,
                               f64 now_sec, b32 *out_redraw) {
    NoteMdTblEdit *ed = md_tbl_get_edit(tab);
    if (!ed || !ed->active || !inp) return;
    i64 start_ln = 0;
    i64 end_ln = 0;
    i32 ncols = 0;
    MdTblAlign aligns[MD_TBL_MAX_COLS];
    mem_zero(aligns, sizeof(aligns));
    if (!md_tbl_find_block_cached(tab, ed->cur_row, &start_ln, &end_ln, aligns, &ncols)) {
        md_tbl_deactivate(tab);
        *out_redraw = 1;
        return;
    }
    ed->tbl_start_line = start_ln;
    ed->tbl_end_line = end_ln;
    ed->cur_col = i32_clamp(0, ed->cur_col, i32_max(0, ncols - 1));
    if (ed->editing) {
        md_tbl_handle_edit_keys(app, tab, ed, inp, start_ln, end_ln, ncols, now_sec, out_redraw);
        return;
    }
    Str typed = note_tbl_common_filter_typed_text(&app->frame, inp);
    if (typed.len > 0) {
        md_tbl_begin_edit(app, tab, ed, ed->cur_row, ed->cur_col, typed, 1);
        *out_redraw = 1;
        return;
    }
    b32 moved = 0;
    b32 edited = 0;
    for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 ctrl = (m & OS_MOD_CTRL) != 0;
        b32 shift = (m & OS_MOD_SHIFT) != 0;
        b32 alt = (m & OS_MOD_ALT) != 0;
        if (k == OS_KEY_ESCAPE) {
            md_tbl_exit_to_line(app, tab, ed, ed->cur_row, now_sec, out_redraw);
            return;
        }
        if (ctrl && shift && !alt && k == OS_KEY_DOWN) {
            i64 nrow = ed->cur_row;
            if (md_tbl_insert_row(&tab->doc, start_ln, end_ln, ed->cur_row, ncols, now_sec, &nrow)) {
                end_ln++;
                ed->tbl_end_line = end_ln;
                ed->cur_row = nrow;
                edited = 1;
                note_app_set_status(app, "Inserted table row");
            }
        } else if (ctrl && shift && !alt && k == OS_KEY_K) {
            i64 nrow = ed->cur_row;
            if (md_tbl_delete_row(&tab->doc, start_ln, end_ln, ed->cur_row, now_sec, &nrow)) {
                end_ln--;
                ed->tbl_end_line = end_ln;
                ed->cur_row = nrow;
                edited = 1;
                note_app_set_status(app, "Deleted table row");
            } else {
                note_app_set_status(app, "Cannot delete header row");
                *out_redraw = 1;
            }
        } else if (alt && shift && !ctrl && k == OS_KEY_RIGHT) {
            if (md_tbl_insert_col(&tab->doc, start_ln, end_ln, ed->cur_col, ncols, aligns, now_sec)) {
                ncols++;
                ed->cur_col++;
                edited = 1;
                note_app_set_status(app, "Inserted table column");
            }
        } else if (alt && shift && !ctrl && k == OS_KEY_LEFT) {
            if (md_tbl_delete_col(&tab->doc, start_ln, end_ln, ed->cur_col, ncols, aligns, now_sec)) {
                ncols--;
                ed->cur_col = i32_clamp(0, ed->cur_col, i32_max(0, ncols - 1));
                edited = 1;
                note_app_set_status(app, "Deleted table column");
            }
        } else if (alt && shift && !ctrl && k == OS_KEY_A) {
            MdTblAlign nal = MD_TBL_ALIGN_DEF;
            if (md_tbl_toggle_col_align(&tab->doc, start_ln, ed->cur_col, ncols, aligns, now_sec, &nal)) {
                aligns[ed->cur_col] = nal;
                edited = 1;
                note_app_set_status_fmt(app, "Column %d alignment: %s", ed->cur_col + 1, md_tbl_align_name(nal));
            }
        } else if (k == OS_KEY_LEFT && !alt && ed->cur_col > 0) {
            ed->cur_col--;
            moved = 1;
        } else if (k == OS_KEY_RIGHT && !alt && ed->cur_col + 1 < ncols) {
            ed->cur_col++;
            moved = 1;
        } else if ((k == OS_KEY_UP || k == OS_KEY_DOWN) && !alt && !ctrl) {
            i64 nr = ed->cur_row;
            if (md_tbl_step_row(ed->cur_row, start_ln, end_ln, k == OS_KEY_UP, &nr)) {
                ed->cur_row = nr;
                moved = 1;
            } else {
                md_tbl_exit_to_line(app, tab, ed, (k == OS_KEY_UP) ? i64_max(0, start_ln - 1) : (end_ln + 1),
                                    now_sec, out_redraw);
                return;
            }
        } else if (k == OS_KEY_TAB && !ctrl && !alt) {
            if (md_tbl_step_tab(tab, ed, start_ln, &end_ln, ncols, shift, now_sec, &edited)) moved = 1;
        } else if ((k == OS_KEY_F2 || k == OS_KEY_RETURN) && !ctrl && !alt) {
            md_tbl_begin_edit(app, tab, ed, ed->cur_row, ed->cur_col, STR_EMPTY, 0);
            *out_redraw = 1;
            return;
        } else if (k == OS_KEY_DELETE || k == OS_KEY_BACKSPACE) {
            if (md_tbl_set_cell(&tab->doc, ed->cur_row, ed->cur_col, ncols, STR_EMPTY, now_sec)) edited = 1;
        } else if (k == OS_KEY_HOME || k == OS_KEY_END) {
            ed->cur_col = (k == OS_KEY_END) ? (ncols - 1) : 0;
            moved = 1;
        } else if (ctrl && !alt && !shift && k == OS_KEY_V) {
            Str clip = os_clipboard_get(&app->frame);
            Str clean = md_tbl_sanitize_paste(&app->frame, clip, 1);
            if (clean.len > 0 && md_tbl_set_cell(&tab->doc, ed->cur_row, ed->cur_col, ncols, clean, now_sec)) {
                edited = 1;
            }
            moved = 1;
        } else if (ctrl && (k == OS_KEY_C || k == OS_KEY_X)) {
            ArenaTemp scratch = scratch_begin(0, 0);
            os_clipboard_set(md_tbl_read_cell_clean(scratch.arena, &tab->doc, ed->cur_row, ed->cur_col));
            scratch_end(scratch);
            if (k == OS_KEY_X && md_tbl_set_cell(&tab->doc, ed->cur_row, ed->cur_col, ncols, STR_EMPTY, now_sec)) {
                edited = 1;
            }
            moved = 1;
        }
    }
    if (edited || moved) md_tbl_finish_nav(app, tab, ed, edited, now_sec, out_redraw);
}

/* ---- Public Test Entrypoints (linked into test_core via note_views.c) ---- */

b32 md_tbl_activate_cell_pub(NoteApp *app, NoteTab *tab, i64 row, i32 col, b32 start_edit) {
    if (!app || !tab) return 0;
    i64 s = 0;
    i64 e = 0;
    i32 nc = 0;
    if (!md_tbl_find_block_cached(tab, row, &s, &e, 0, &nc)) return 0;
    NoteMdTblEdit *ed = md_tbl_ensure_edit(tab);
    if (!ed) return 0;
    ed->active = 1;
    ed->tbl_start_line = s;
    ed->tbl_end_line = e;
    ed->cur_row = row;
    ed->cur_col = i32_clamp(0, col, i32_max(0, nc - 1));
    ed->editing = 0;
    if (start_edit) md_tbl_begin_edit(app, tab, ed, row, ed->cur_col, STR_EMPTY, 0);
    return 1;
}

void md_tbl_handle_keys_pub(NoteApp *app, NoteTab *tab, const OS_Input *inp, f64 now_sec, b32 *out_redraw) {
    md_tbl_handle_keys(app, tab, inp, now_sec, out_redraw);
}

b32 md_tbl_insert_row_pub(NoteDoc *doc, i64 cur_row, f64 now_sec, i64 *out_new_row) {
    i64 s = 0;
    i64 e = 0;
    i32 nc = 0;
    if (!md_tbl_find_block(doc, cur_row, &s, &e, 0, &nc)) return 0;
    return md_tbl_insert_row(doc, s, e, cur_row, nc, now_sec, out_new_row);
}

b32 md_tbl_delete_row_pub(NoteDoc *doc, i64 cur_row, f64 now_sec, i64 *out_next_row) {
    i64 s = 0;
    i64 e = 0;
    i32 nc = 0;
    if (!md_tbl_find_block(doc, cur_row, &s, &e, 0, &nc)) return 0;
    return md_tbl_delete_row(doc, s, e, cur_row, now_sec, out_next_row);
}

b32 md_tbl_insert_col_pub(NoteDoc *doc, i64 cur_row, i32 after_col, f64 now_sec) {
    i64 s = 0;
    i64 e = 0;
    i32 nc = 0;
    MdTblAlign al[MD_TBL_MAX_COLS];
    mem_zero(al, sizeof(al));
    if (!md_tbl_find_block(doc, cur_row, &s, &e, al, &nc)) return 0;
    return md_tbl_insert_col(doc, s, e, after_col, nc, al, now_sec);
}

b32 md_tbl_delete_col_pub(NoteDoc *doc, i64 cur_row, i32 del_col, f64 now_sec) {
    i64 s = 0;
    i64 e = 0;
    i32 nc = 0;
    MdTblAlign al[MD_TBL_MAX_COLS];
    mem_zero(al, sizeof(al));
    if (!md_tbl_find_block(doc, cur_row, &s, &e, al, &nc)) return 0;
    return md_tbl_delete_col(doc, s, e, del_col, nc, al, now_sec);
}

b32 md_tbl_toggle_align_pub(NoteDoc *doc, i64 cur_row, i32 col, f64 now_sec, u8 *out_new_align) {
    i64 s = 0;
    i64 e = 0;
    i32 nc = 0;
    MdTblAlign al[MD_TBL_MAX_COLS];
    mem_zero(al, sizeof(al));
    if (!md_tbl_find_block(doc, cur_row, &s, &e, al, &nc)) return 0;
    MdTblAlign nal = MD_TBL_ALIGN_DEF;
    if (!md_tbl_toggle_col_align(doc, s, col, nc, al, now_sec, &nal)) return 0;
    if (out_new_align) *out_new_align = (u8)nal;
    return 1;
}
