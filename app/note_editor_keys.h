#pragma once

/* app/note_editor_keys.h — Core editor keyboard & text input routing (included by note_views.c). */

#include "app/note_autopair.h"

static void note_handle_editor_keys(NoteApp *app, NoteTab *tab, const OS_Input *inp,
                                    f64 now_sec, b32 *out_redraw) {
    if (!tab) return;
    b32 edited = 0;
    b32 moved = 0;

    b32 code_mode = (tab->lang != SYN_LANG_PLAIN && !tab->doc.is_binary);
    Str tpath = str_from_cstr(tab->path);
    b32 colon_indent = (tab->lang == SYN_LANG_PYTHON || tab->lang == SYN_LANG_GDSCRIPT ||
                        str_ends_with_nocase(tpath, STR(".yml")) ||
                        str_ends_with_nocase(tpath, STR(".yaml")) ||
                        str_ends_with_nocase(tpath, STR(".nim")));
    i32 eff_tw = note_tab_effective_tab_width(app, tab);
    b32 eff_sp = note_tab_effective_use_spaces(app, tab);

    if (inp->text_len > 0) {
        Str typed = str_make(inp->text_utf8, inp->text_len);
        if (note_mc_count(tab) > 1) {
            if (note_mc_insert_text(app, tab, typed, now_sec)) edited = 1;
        } else if (note_handle_wrap_selection(app, tab, typed, now_sec)) {
            edited = 1;
        } else if (note_word_try_insert_pending_fmt(app, tab, typed, now_sec)) {
            edited = 1;
        } else if (note_autopair_handle_text(app, tab, typed, now_sec, &moved)) {
            if (!moved) edited = 1;
        } else if (doc_insert_text_code(&tab->doc, typed, code_mode && app->auto_indent, eff_tw, now_sec)) {
            edited = 1;
        }
    }

    i32 lh = editor_line_height(app);
    i32 page_lines = i32_max(NV_PAGE_MIN_LINES,
                             (app->anchors.editor_rect.h - editor_text_pad_y(app)) / lh - 1);

    for (isize i = 0; !inp->ime_active && i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        if (note_v3_mc_handle_key(app, tab, k, m, now_sec, &edited, &moved)) continue;
        b32 ctrl  = (m & OS_MOD_CTRL) != 0;
        b32 shift = (m & OS_MOD_SHIFT) != 0;
        b32 alt   = (m & OS_MOD_ALT) != 0;

        if (k == OS_KEY_ESCAPE) {
            doc_clear_sel(&tab->doc);
            tab->preferred_x_px = IDX_NONE;
            moved = 1;
        } else if (alt && !shift && !ctrl && k == OS_KEY_UP &&
                   !note_cmd_has_override(app, CMD_MOVE_LINE_UP)) {
            if (doc_move_lines(&tab->doc, -1, now_sec)) edited = 1;
        } else if (alt && !shift && !ctrl && k == OS_KEY_DOWN &&
                   !note_cmd_has_override(app, CMD_MOVE_LINE_DOWN)) {
            if (doc_move_lines(&tab->doc, 1, now_sec)) edited = 1;
        } else if (ctrl && !shift && !alt && k == OS_KEY_A &&
                   !note_cmd_has_override(app, CMD_SELECT_ALL)) {
            doc_select_all(&tab->doc);
            tab->preferred_x_px = IDX_NONE;
            moved = 1;
        } else if (ctrl && shift && !alt && k == OS_KEY_L &&
                   !note_cmd_has_override(app, CMD_SELECT_LINE)) {
            doc_select_line(&tab->doc);
            tab->preferred_x_px = IDX_NONE;
            moved = 1;
        } else if (ctrl && !shift && !alt && k == OS_KEY_C &&
                   !note_cmd_has_override(app, CMD_COPY)) {
            (void)note_cmd_exec(app, CMD_COPY, now_sec);
        } else if (ctrl && !shift && !alt && k == OS_KEY_X &&
                   !note_cmd_has_override(app, CMD_CUT)) {
            if (note_cmd_exec(app, CMD_CUT, now_sec)) edited = 1;
        } else if (ctrl && !shift && !alt && k == OS_KEY_V &&
                   !note_cmd_has_override(app, CMD_PASTE)) {
            Str clip = os_clipboard_get(&app->frame);
            if (clip.len > 0 && doc_paste_text(&tab->doc, clip, now_sec)) edited = 1;
        } else if (ctrl && shift && !alt && k == OS_KEY_K &&
                   !note_cmd_has_override(app, CMD_DELETE_LINE)) {
            if (doc_delete_line(&tab->doc, now_sec)) edited = 1;
        } else if (ctrl && !shift && !alt && k == OS_KEY_SLASH &&
                   !note_cmd_has_override(app, CMD_TOGGLE_COMMENT)) {
            Str cpfx = (tab->custom_lang_id > 0) ? note_data_lang_comment_prefix(app, tab->custom_lang_id) : STR_EMPTY;
            Str pfx = (cpfx.len > 0) ? cpfx : syn_line_comment_prefix(tab->lang);
            if (pfx.len == 0) pfx = STR("//");
            if (doc_toggle_line_comment(&tab->doc, pfx, now_sec)) edited = 1;
        } else if (k == OS_KEY_RETURN && !alt) {
            if (tab->lang == SYN_LANG_MARKDOWN && md_handle_enter_key(app, tab, shift, ctrl, now_sec)) {
                edited = 1;
            } else if (ctrl) {
                if (doc_insert_line_rel(&tab->doc, shift, app->auto_indent, now_sec)) edited = 1;
            } else if (doc_insert_newline_code(&tab->doc, app->auto_indent, code_mode, colon_indent,
                                               eff_tw, eff_sp, now_sec)) {
                edited = 1;
            }
        } else if (k == OS_KEY_TAB && !ctrl && !alt) {
            if (tab->lang == SYN_LANG_MARKDOWN && md_handle_tab_key(app, tab, shift, now_sec)) edited = 1;
            else if (doc_indent_selection(&tab->doc, shift, eff_tw, eff_sp, now_sec)) edited = 1;
        } else if (k == OS_KEY_BACKSPACE) {
            if (note_autopair_handle_backspace(app, tab, m, now_sec)) edited = 1;
            else if (tab->lang == SYN_LANG_MARKDOWN && md_handle_backspace_key(app, tab, m, now_sec)) edited = 1;
            else if (doc_backspace_smart(&tab->doc, ctrl && !shift, ctrl && shift,
                                         code_mode && eff_sp, eff_tw, now_sec)) edited = 1;
        } else if (k == OS_KEY_DELETE) {
            if (doc_delete(&tab->doc, ctrl, now_sec)) edited = 1;
        } else if (k == OS_KEY_LEFT) {
            i64 lo = 0;
            i64 hi = 0;
            i64 dst = (!shift && !ctrl && doc_sel_range(&tab->doc, &lo, &hi))
                          ? lo
                          : (ctrl ? doc_word_left(&tab->doc, tab->doc.cursor)
                                  : doc_step_left(&tab->doc, tab->doc.cursor));
            doc_move_cursor(&tab->doc, dst, shift);
            tab->preferred_x_px = IDX_NONE;
            moved = 1;
        } else if (k == OS_KEY_RIGHT) {
            i64 lo = 0;
            i64 hi = 0;
            i64 dst = (!shift && !ctrl && doc_sel_range(&tab->doc, &lo, &hi))
                          ? hi
                          : (ctrl ? doc_word_right(&tab->doc, tab->doc.cursor)
                                  : doc_step_right(&tab->doc, tab->doc.cursor));
            doc_move_cursor(&tab->doc, dst, shift);
            tab->preferred_x_px = IDX_NONE;
            moved = 1;
        } else if (k == OS_KEY_UP && !alt) {
            editor_move_vertical_visual(app, tab, -1, shift);
            moved = 1;
        } else if (k == OS_KEY_DOWN && !alt) {
            if (!shift && tab->lang == SYN_LANG_MARKDOWN && tab->md_wysiwyg &&
                md_handle_down_escape_eof(tab, now_sec)) {
                edited = 1;
            } else {
                editor_move_vertical_visual(app, tab, 1, shift);
                moved = 1;
            }
        } else if (k == OS_KEY_HOME) {
            if (ctrl) {
                doc_move_cursor(&tab->doc, 0, shift);
                tab->preferred_x_px = IDX_NONE;
            } else {
                editor_move_home_end(app, tab, 0, shift, 0);
            }
            moved = 1;
        } else if (k == OS_KEY_END) {
            if (ctrl) {
                doc_move_cursor(&tab->doc, tab->doc.total_bytes, shift);
                tab->preferred_x_px = IDX_NONE;
            } else {
                editor_move_home_end(app, tab, 1, shift, 0);
            }
            moved = 1;
        } else if (k == OS_KEY_PAGE_UP) {
            editor_move_vertical_visual(app, tab, -page_lines, shift);
            moved = 1;
        } else if (k == OS_KEY_PAGE_DOWN) {
            editor_move_vertical_visual(app, tab, page_lines, shift);
            moved = 1;
        }
    }

    if (edited) {
        tab->preferred_x_px = IDX_NONE;
        note_mark_scratch_edited(app, tab, now_sec);
        note_app_ensure_cursor_visible(app, tab);
        app->caret_blink_epoch = now_sec;
        app->caret_visible = 1;
        *out_redraw = 1;
    } else if (moved) {
        note_undo_break_coalesce(&tab->doc);
        note_app_ensure_cursor_visible(app, tab);
        app->caret_blink_epoch = now_sec;
        app->caret_visible = 1;
        *out_redraw = 1;
    }
}
