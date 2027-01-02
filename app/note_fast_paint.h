#pragma once

/*
 * app/note_fast_paint.h — Single-Row & Status-Bar Partial Dirty-Rect Fast Path (Pure C11).
 *
 * Included by app/note_views.c right before app/note_editor_view.h.
 * When the framebuffer is preserved and a frame only modifies the active line
 * (typing, backspace, delete, Left/Right/Home/End) or flips the caret blink,
 * repaints only the affected editor row(s) + status bar and presents those exact
 * OS_Rects so typing/blink latency approaches raw CPU L2 + X11 SHM speed-of-light.
 */

enum {
    NFP_TRIPLE_QUOTE_LEN = 3,
    NFP_HTML_OPEN_LEN    = 4,
};

static b32 note_line_has_ml_delim(Str line) {
    if (!line.data || line.len <= 0) return 0;
    isize eff = line.len;
    while (eff > 0 && line.data[eff - 1] == '\r') eff--;
    if (eff > 0 && (line.data[eff - 1] == '\\' || line.data[eff - 1] == '|' || line.data[eff - 1] == '>')) return 1;
    for (isize i = 0; i < eff; ++i) {
        u8 ch = line.data[i];
        if (ch == '`' || ch == '<' || ch == '>') return 1;
        if (ch == '~' && i + 2 < eff && line.data[i + 1] == '~' && line.data[i + 2] == '~') return 1;
        if (ch == '{' && i + 1 < eff && line.data[i + 1] == '-') return 1;
        if (ch == '-' && i + 1 < eff && line.data[i + 1] == '}') return 1;
        if (ch == '/' && i + 1 < eff && line.data[i + 1] == '*') return 1;
        if (ch == '*' && i + 1 < eff && line.data[i + 1] == '/') return 1;
        if (ch == '?' && i + 1 < eff && line.data[i + 1] == '>') return 1;
        if (ch == 'r' && i + 1 < eff && line.data[i + 1] == '#') return 1;
        if (ch == 'R' && i + 1 < eff && line.data[i + 1] == '"') return 1;
        if (ch == '[' && i + 1 < eff && (line.data[i + 1] == '=' || line.data[i + 1] == '[')) return 1;
        if (ch == ']' && i + 1 < eff && (line.data[i + 1] == '=' || line.data[i + 1] == ']')) return 1;
        if ((ch == '"' || ch == '\'') && i + 2 < eff &&
            line.data[i + 1] == ch && line.data[i + 2] == ch) {
            return 1;
        }
        if (ch == '-' && i + 2 < eff && line.data[i + 1] == '-' && line.data[i + 2] == '>') return 1;
    }
    if (str_find(line, STR("CGPROGRAM")) >= 0 || str_find(line, STR("HLSLPROGRAM")) >= 0 ||
        str_find(line, STR("CGINCLUDE")) >= 0 || str_find(line, STR("HLSLINCLUDE")) >= 0 ||
        str_find(line, STR("ENDCG")) >= 0 || str_find(line, STR("ENDHLSL")) >= 0) {
        return 1;
    }
    return 0;
}

static void note_fast_paint_capture(NoteApp *app, const NoteTab *tab, const OS_Input *inp,
                                    const SwCanvas *c, Rect text_r, i32 base_x, i32 wrap_w,
                                    i32 lh, i32 fpx, i32 text_dy, i32 eff_tab_w, i64 cur_line,
                                    b32 has_sel, i32 cur_y, i32 cur_nseg, i32 cur_syn_off,
                                    Str cur_str, const SynSpan *spans, i32 span_count) {
    NoteFastPaint *fp = &app->fast_paint;
    mem_zero(fp, sizeof(*fp));
    if (!tab || !inp || !c || cur_nseg <= 0 || cur_y < text_r.y) return;
    if (inp->ime_active || inp->ime_changed) return;
    if (tab->md_wysiwyg || tab->word_mode || tab->hex_mode) return;
    if (app->show_reveal_codes || app->show_outline || app->show_search_panel ||
        note_console_is_open(app) || app->macro_recording || app->split_active) return;
    if (app->popover != POP_NONE || app->find_open || app->goto_open || app->hover_tooltip.active ||
        app->autoscroll.mode != NOTE_AUTOSCROLL_IDLE) return;
    if (app->save_toast.active) {
        fp->had_save_toast = 1;
        return;
    }
    if (tab->scroll_px_off != 0.0f || tab->scroll_rem_px != 0.0f || tab->scroll_vel_px != 0.0f) return;

    b32 syn_clean = 1;
    if (app->syntax_highlight && tab->lang != SYN_LANG_PLAIN) {
        if (cur_syn_off < 0) {
            syn_clean = 0;
        } else {
            for (i32 i = 0; i < span_count; ++i) {
                if (spans[i].start >= cur_syn_off) break;
                if (spans[i].end >= cur_syn_off) {
                    syn_clean = 0;
                    break;
                }
            }
        }
    }

    fp->valid                 = 1;
    fp->win_w                 = c->w;
    fp->win_h                 = c->h;
    fp->active_tab            = app->active_tab;
    fp->tab_count             = app->tab_count;
    fp->theme_id              = app->theme_id;
    fp->dpi_scale             = app->dpi_scale;
    fp->zoom                  = app->zoom;
    fp->editor_font_size      = app->editor_font_size;
    fp->wide_margin           = app->wide_margin;
    fp->show_line_numbers     = app->show_line_numbers;
    fp->word_wrap             = note_tab_effective_word_wrap(app, tab);
    fp->show_whitespace       = note_tab_effective_show_ws(app, tab);
    fp->syntax_highlight      = app->syntax_highlight;
    fp->distraction_free      = app->distraction_free;
    fp->focused               = inp->focused;
    fp->mouse_in_window       = inp->mouse_in_window;
    fp->mouse_x               = inp->mouse_x;
    fp->mouse_y               = inp->mouse_y;
    fp->had_status_msg        = app->status_msg[0] ? 1 : 0;
    fp->had_save_toast        = app->save_toast.active ? 1 : 0;
    fp->had_sel               = has_sel;
    fp->doc_dirty             = tab->doc.dirty;
    fp->scratch_has_file      = tab->scratch_has_file;
    fp->is_binary             = tab->doc.is_binary;
    fp->lang                  = tab->lang;
    fp->eol                   = tab->doc.eol;
    fp->updater_stage         = app->updater.stage;
    fp->total_lines           = doc_total_lines(&tab->doc);
    fp->top_line              = tab->top_line;
    fp->top_subrow            = tab->top_subrow;
    fp->scroll_x              = tab->scroll_x;
    fp->cur_line              = cur_line;
    fp->cursor                = tab->doc.cursor;
    fp->edit_gen              = tab->doc.edit_gen;
    fp->cur_line_y            = cur_y;
    fp->cur_line_nseg         = cur_nseg;
    fp->cur_line_has_ml_delim = note_line_has_ml_delim(cur_str);
    fp->cur_line_syn_clean    = syn_clean;
    fp->text_r                = text_r;
    fp->base_x                = base_x;
    fp->wrap_w                = wrap_w;
    fp->lh                    = lh;
    fp->fpx                   = fpx;
    fp->text_dy               = text_dy;
    fp->eff_tab_w             = eff_tab_w;
    fp->eff_use_spaces        = note_tab_effective_use_spaces(app, tab);
    fp->has_bom               = tab->doc.has_bom;
    fp->font_render_mode      = app->font_render_mode;
    cstr_copy_cstr(fp->editor_font, (isize)sizeof(fp->editor_font), app->editor_font);
    cstr_copy_cstr(fp->updater_avail_ver, (isize)sizeof(fp->updater_avail_ver), app->updater.available_version);
    cstr_copy_cstr(fp->display_title, (isize)sizeof(fp->display_title), tab->display_title);
    NoteAppV3State *v3 = note_app_v3_ensure(app);
    if (!v3) {
        fp->valid = 0;
        return;
    }
    v3->fp_code_font_hash = hash64_str(str_from_cstr(app->code_font));
    v3->fp_font_style = (u8)editor_tab_font_style(tab);
}

static b32 note_fast_paint_can_run(const NoteApp *app, const NoteTab *tab,
                                   const OS_Input *inp, const SwCanvas *c) {
#if defined(BASE_UI_VERIFY) && BASE_UI_VERIFY
    if (c && c->verify) return 0;
#endif
    const NoteFastPaint *fp = &app->fast_paint;
    if (!fp->valid || !tab || !os_window_fb_preserved() || inp->exposed) return 0;
    if (inp->ime_active || inp->ime_changed) return 0;
    if (tab->md_wysiwyg || tab->word_mode || tab->hex_mode) return 0;
    if (app->show_reveal_codes || app->show_outline || app->show_search_panel ||
        note_console_is_open(app) || app->macro_recording || app->split_active) return 0;
    if (app->popover != POP_NONE || app->find_open || app->goto_open ||
        app->autoscroll.mode != NOTE_AUTOSCROLL_IDLE) return 0;
    if (app->focus != FOCUS_EDITOR || app->status_msg[0] || fp->had_status_msg) return 0;
    if (app->save_toast.active || fp->had_save_toast) return 0;
    if (c->w != fp->win_w || c->h != fp->win_h) return 0;
    if (app->active_tab != fp->active_tab || app->tab_count != fp->tab_count) return 0;
    if (app->theme_id != fp->theme_id || app->dpi_scale != fp->dpi_scale || app->zoom != fp->zoom) return 0;
    if (app->editor_font_size != fp->editor_font_size || app->wide_margin != fp->wide_margin) return 0;
    if (app->show_line_numbers != fp->show_line_numbers || note_tab_effective_word_wrap(app, tab) != fp->word_wrap) return 0;
    if (note_tab_effective_show_ws(app, tab) != fp->show_whitespace || app->syntax_highlight != fp->syntax_highlight) return 0;
    if (app->distraction_free != fp->distraction_free) return 0;
    if (inp->focused != fp->focused || inp->mouse_in_window != fp->mouse_in_window) return 0;
    if (f32_abs(inp->scroll_x) > OS_SCROLL_EPS || f32_abs(inp->scroll_y) > OS_SCROLL_EPS) return 0;
    for (i32 i = 0; i < OS_MBTN_COUNT; ++i) {
        if (inp->btn_pressed[i] || inp->btn_released[i] || inp->btn_down[i]) return 0;
    }
    if (inp->mouse_x != fp->mouse_x || inp->mouse_y != fp->mouse_y) {
        b32 prev_in = ui_region_contains(fp->text_r, fp->mouse_x, fp->mouse_y);
        b32 cur_in = ui_region_contains(fp->text_r, inp->mouse_x, inp->mouse_y);
        if (!prev_in || !cur_in || app->hover_tooltip.active ||
            (inp->mods & OS_MOD_CTRL) != 0u) {
            return 0;
        }
    }
    if (tab->doc.has_sel || fp->had_sel) return 0;
    if (tab->doc.dirty != fp->doc_dirty || tab->scratch_has_file != fp->scratch_has_file) return 0;
    if (tab->doc.is_binary != fp->is_binary || tab->lang != fp->lang || tab->doc.eol != fp->eol) return 0;
    if (tab->doc.has_bom != fp->has_bom || app->font_render_mode != fp->font_render_mode) return 0;
    if (note_tab_effective_tab_width(app, tab) != fp->eff_tab_w) return 0;
    if (note_tab_effective_use_spaces(app, tab) != fp->eff_use_spaces) return 0;
    if (!cstr_eq(app->editor_font, fp->editor_font)) return 0;
    if (app->updater.stage != fp->updater_stage) return 0;
    if (!cstr_eq(app->updater.available_version, fp->updater_avail_ver)) return 0;
    if (doc_total_lines(&tab->doc) != fp->total_lines) return 0;
    if (tab->top_line != fp->top_line || tab->top_subrow != fp->top_subrow) return 0;
    if (tab->scroll_x != fp->scroll_x) return 0;
    if (tab->scroll_px_off != 0.0f || tab->scroll_rem_px != 0.0f || tab->scroll_vel_px != 0.0f) return 0;
    if (!cstr_eq(tab->display_title, fp->display_title)) return 0;
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (!v3) return 0;
    if (v3->fp_font_style != (u8)editor_tab_font_style(tab)) return 0;
    if (v3->fp_code_font_hash != hash64_str(str_from_cstr(app->code_font))) return 0;
    return 1;
}
