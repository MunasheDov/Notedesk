#pragma once

/*
 * app/note_macro.h — Keystroke Macro Recorder & Atomic Undo Player (Pure C11).
 *
 * Records editor text input and editing/navigation keystrokes in a heap-allocated
 * NoteMacroState (up to NOTE_MACRO_MAX_STEPS = 512) and replays them onto the active
 * tab wrapped in a single note_undo_begin_group()/end_group() transaction.
 * Zero libc/POSIX headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_ui.h"

enum {
    NOTE_MACRO_MAX_STEPS = 512,
    NOTE_MACRO_TEXT_CAP  = 32,
    NOTE_MACRO_STEP_TEXT = 0,
    NOTE_MACRO_STEP_KEY  = 1,
    NMAC_PAGE_LINES      = 24,
    NMAC_CLIP_MAX_BYTES  = 4 * 1024 * 1024,
    NMAC_STEP_PAD        = 3,
};

typedef struct {
    u8     kind;
    u8     _pad[NMAC_STEP_PAD];
    OS_Key key;
    u32    mods;
    u8     text[NOTE_MACRO_TEXT_CAP];
    i32    len;
} NoteMacroStep;

typedef struct {
    NoteMacroStep steps[NOTE_MACRO_MAX_STEPS];
    i32           count;
    b32           overflowed;
    b32           playing;
} NoteMacroState;

static NoteMacroState *nmac_ensure(NoteApp *app) {
    if (!app) return 0;
    if (!app->macro_state) {
        app->macro_state = os_mem_calloc(1, sizeof(NoteMacroState));
    }
    return (NoteMacroState *)app->macro_state;
}

static b32 nmac_is_recordable_key(OS_Key k, u32 mods) {
    b32 ctrl = (mods & OS_MOD_CTRL) != 0;
    b32 shift = (mods & OS_MOD_SHIFT) != 0;
    b32 alt = (mods & OS_MOD_ALT) != 0;

    if (alt) {
        return (!ctrl && !shift && (k == OS_KEY_UP || k == OS_KEY_DOWN)) ? 1 : 0;
    }
    if (k == OS_KEY_RETURN || k == OS_KEY_BACKSPACE || k == OS_KEY_DELETE ||
        k == OS_KEY_LEFT || k == OS_KEY_RIGHT || k == OS_KEY_UP || k == OS_KEY_DOWN ||
        k == OS_KEY_HOME || k == OS_KEY_END || k == OS_KEY_PAGE_UP || k == OS_KEY_PAGE_DOWN) {
        return 1;
    }
    if (k == OS_KEY_TAB && !ctrl) return 1;
    if (k == OS_KEY_ESCAPE && !ctrl && !shift) return 1;
    if (ctrl && !shift &&
        (k == OS_KEY_A || k == OS_KEY_C || k == OS_KEY_X ||
         k == OS_KEY_V || k == OS_KEY_D || k == OS_KEY_SLASH)) {
        return 1;
    }
    if (ctrl && shift && (k == OS_KEY_K || k == OS_KEY_L)) return 1;
    return 0;
}

static b32 nmac_tab_is_editable_text(const NoteTab *tab) {
    if (!tab || tab->is_diff || tab->doc.is_binary || tab->hex_mode || tab->is_virtual_doc) {
        return 0;
    }
    NoteViewId v = tab->view_id;
    if (v == VIEW_JSON_TREE || v == VIEW_HTML_WYSIWYG || v == VIEW_BIN_INFO ||
        v == VIEW_SQLITE || v == VIEW_HEX || v == VIEW_TABLE) {
        return 0;
    }
    return 1;
}

static void nmac_push_text_chunks(NoteMacroState *ms, const u8 *bytes, isize len) {
    isize off = 0;
    while (off < len) {
        if (ms->count >= NOTE_MACRO_MAX_STEPS) {
            ms->overflowed = 1;
            return;
        }
        isize take = isize_min(len - off, (isize)NOTE_MACRO_TEXT_CAP);
        if (off + take < len) {
            while (take > 1 && (bytes[off + take] & UTF8_CONT_MASK) == UTF8_CONT_TAG) {
                take--;
            }
        }
        NoteMacroStep *st = &ms->steps[ms->count++];
        mem_zero(st, sizeof(*st));
        st->kind = NOTE_MACRO_STEP_TEXT;
        st->len = (i32)take;
        mem_copy(st->text, bytes + off, (usize)take);
        off += take;
    }
}

static b32 nmac_exec_clipboard(NoteTab *tab, b32 is_cut, f64 now_sec) {
    i64 lo = 0;
    i64 hi = 0;
    b32 had_sel = doc_sel_range(&tab->doc, &lo, &hi);
    if (!had_sel) {
        i64 ln = doc_line_from_offset(&tab->doc, tab->doc.cursor);
        i64 le = 0;
        doc_line_bounds(&tab->doc, ln, &lo, &le, &hi);
    }
    if (hi <= lo || (hi - lo) > (i64)NMAC_CLIP_MAX_BYTES) return 0;
    i64 len = hi - lo;
    u8 *tmp = (u8 *)os_mem_alloc((usize)len);
    if (tmp) {
        i64 got = doc_read_bytes(&tab->doc, lo, tmp, len);
        os_clipboard_set(str_make(tmp, (isize)got));
        os_mem_free(tmp);
    }
    if (is_cut) {
        return had_sel ? doc_backspace(&tab->doc, 0, 0, now_sec)
                       : doc_delete_line(&tab->doc, now_sec);
    }
    return 0;
}

static void nmac_replay_key(NoteApp *app, NoteTab *tab, OS_Key k, u32 m,
                            b32 code_mode, b32 colon_indent, i32 eff_tw, b32 eff_sp,
                            f64 now_sec, b32 *io_edited, b32 *io_moved) {
    b32 ctrl = (m & OS_MOD_CTRL) != 0;
    b32 shift = (m & OS_MOD_SHIFT) != 0;
    b32 alt = (m & OS_MOD_ALT) != 0;

    if (k == OS_KEY_ESCAPE) {
        doc_clear_sel(&tab->doc);
        *io_moved = 1;
    } else if (alt && (k == OS_KEY_UP || k == OS_KEY_DOWN)) {
        if (doc_move_lines(&tab->doc, k == OS_KEY_UP ? -1 : 1, now_sec)) *io_edited = 1;
    } else if (ctrl && k == OS_KEY_A) {
        doc_select_all(&tab->doc);
        *io_moved = 1;
    } else if (ctrl && shift && k == OS_KEY_L) {
        doc_select_line(&tab->doc);
        *io_moved = 1;
    } else if (ctrl && (k == OS_KEY_C || k == OS_KEY_X)) {
        if (nmac_exec_clipboard(tab, k == OS_KEY_X, now_sec)) *io_edited = 1;
    } else if (ctrl && k == OS_KEY_V) {
        ArenaTemp scr = scratch_begin(0, 0);
        Str clip = os_clipboard_get(scr.arena);
        if (clip.len > 0 && doc_paste_text(&tab->doc, clip, now_sec)) *io_edited = 1;
        scratch_end(scr);
    } else if (ctrl && k == OS_KEY_D) {
        if (doc_duplicate_selection_or_line(&tab->doc, now_sec)) *io_edited = 1;
    } else if (ctrl && shift && k == OS_KEY_K) {
        if (doc_delete_line(&tab->doc, now_sec)) *io_edited = 1;
    } else if (ctrl && k == OS_KEY_SLASH) {
        Str pfx = syn_line_comment_prefix(tab->lang);
        if (doc_toggle_line_comment(&tab->doc, pfx, now_sec)) *io_edited = 1;
    } else if (k == OS_KEY_RETURN && !alt) {
        if (ctrl) {
            if (doc_insert_line_rel(&tab->doc, shift, app->auto_indent, now_sec)) *io_edited = 1;
        } else if (doc_insert_newline_code(&tab->doc, app->auto_indent, code_mode, colon_indent,
                                           eff_tw, eff_sp, now_sec)) {
            *io_edited = 1;
        }
    } else if (k == OS_KEY_TAB && !ctrl && !alt) {
        if (doc_indent_selection(&tab->doc, shift, eff_tw, eff_sp, now_sec)) *io_edited = 1;
    } else if (k == OS_KEY_BACKSPACE) {
        if (doc_backspace_smart(&tab->doc, ctrl && !shift, ctrl && shift,
                                code_mode && eff_sp, eff_tw, now_sec)) {
            *io_edited = 1;
        }
    } else if (k == OS_KEY_DELETE) {
        if (doc_delete(&tab->doc, ctrl, now_sec)) *io_edited = 1;
    } else if (k == OS_KEY_LEFT) {
        i64 lo = 0;
        i64 hi = 0;
        i64 dst = (!shift && !ctrl && doc_sel_range(&tab->doc, &lo, &hi))
                      ? lo
                      : (ctrl ? doc_word_left(&tab->doc, tab->doc.cursor)
                              : doc_step_left(&tab->doc, tab->doc.cursor));
        doc_move_cursor(&tab->doc, dst, shift);
        *io_moved = 1;
    } else if (k == OS_KEY_RIGHT) {
        i64 lo = 0;
        i64 hi = 0;
        i64 dst = (!shift && !ctrl && doc_sel_range(&tab->doc, &lo, &hi))
                      ? hi
                      : (ctrl ? doc_word_right(&tab->doc, tab->doc.cursor)
                              : doc_step_right(&tab->doc, tab->doc.cursor));
        doc_move_cursor(&tab->doc, dst, shift);
        *io_moved = 1;
    } else if (k == OS_KEY_UP && !alt) {
        doc_move_vertical_logical(&tab->doc, -1, shift);
        *io_moved = 1;
    } else if (k == OS_KEY_DOWN && !alt) {
        doc_move_vertical_logical(&tab->doc, 1, shift);
        *io_moved = 1;
    } else if (k == OS_KEY_HOME) {
        if (ctrl) doc_move_cursor(&tab->doc, 0, shift);
        else doc_move_home(&tab->doc, shift);
        *io_moved = 1;
    } else if (k == OS_KEY_END) {
        if (ctrl) doc_move_cursor(&tab->doc, tab->doc.total_bytes, shift);
        else doc_move_end(&tab->doc, shift);
        *io_moved = 1;
    } else if (k == OS_KEY_PAGE_UP) {
        doc_move_vertical_logical(&tab->doc, -NMAC_PAGE_LINES, shift);
        *io_moved = 1;
    } else if (k == OS_KEY_PAGE_DOWN) {
        doc_move_vertical_logical(&tab->doc, NMAC_PAGE_LINES, shift);
        *io_moved = 1;
    }
}

void note_macro_free(NoteApp *app) {
    if (!app) return;
    os_mem_free(app->macro_state);
    app->macro_state = 0;
    app->macro_recording = 0;
}

void note_macro_toggle_record(NoteApp *app) {
    if (!app) return;
    NoteMacroState *ms = nmac_ensure(app);
    if (!ms) return;

    if (!app->macro_recording) {
        ms->count = 0;
        ms->overflowed = 0;
        app->macro_recording = 1;
        note_app_set_status(app, "Recording macro\xE2\x80\xA6");
    } else {
        app->macro_recording = 0;
        note_app_set_status_fmt(app, "Macro recorded (%d steps)", ms->count);
    }
    app->fast_paint.valid = 0;
    app->immediate_redraw = 1;
}

void note_macro_capture_input(NoteApp *app, const OS_Input *inp) {
    if (!app || !inp || !app->macro_recording) return;
    if (app->focus != FOCUS_EDITOR || app->popover != POP_NONE) return;
    if (!nmac_tab_is_editable_text(note_app_active_tab(app))) return;
    NoteMacroState *ms = nmac_ensure(app);
    if (!ms || ms->playing) return;

    if (inp->text_len > 0) {
        nmac_push_text_chunks(ms, inp->text_utf8, inp->text_len);
    }

    if (inp->ime_active) return;
    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        if (!nmac_is_recordable_key(k, m)) continue;
        if (ms->count >= NOTE_MACRO_MAX_STEPS) {
            ms->overflowed = 1;
            break;
        }
        NoteMacroStep *st = &ms->steps[ms->count++];
        mem_zero(st, sizeof(*st));
        st->kind = NOTE_MACRO_STEP_KEY;
        st->key = k;
        st->mods = m;
    }
}

b32 note_macro_play(NoteApp *app, f64 now_sec) {
    if (!app) return 0;
    NoteTab *tab = note_app_active_tab(app);
    if (!nmac_tab_is_editable_text(tab)) return 0;

    NoteMacroState *ms = (NoteMacroState *)app->macro_state;
    if (!ms || ms->count <= 0 || ms->playing) {
        note_app_set_status(app, "No macro recorded");
        return 0;
    }

    if (app->macro_recording) app->macro_recording = 0;
    ms->playing = 1;

    b32 code_mode = (tab->lang != SYN_LANG_PLAIN && !tab->doc.is_binary) ? 1 : 0;
    b32 colon_indent = (tab->lang == SYN_LANG_PYTHON) ? 1 : 0;
    i32 eff_tw = note_tab_effective_tab_width(app, tab);
    b32 eff_sp = note_tab_effective_use_spaces(app, tab);
    b32 edited = 0;
    b32 moved = 0;

    note_undo_begin_group(&tab->doc);
    for (i32 i = 0; i < ms->count; ++i) {
        const NoteMacroStep *st = &ms->steps[i];
        if (st->kind == NOTE_MACRO_STEP_TEXT && st->len > 0) {
            Str typed = str_make(st->text, (isize)st->len);
            if (doc_insert_text(&tab->doc, typed, now_sec, 0)) edited = 1;
        } else if (st->kind == NOTE_MACRO_STEP_KEY) {
            nmac_replay_key(app, tab, st->key, st->mods, code_mode, colon_indent,
                            eff_tw, eff_sp, now_sec, &edited, &moved);
        }
    }
    note_undo_end_group(&tab->doc);
    ms->playing = 0;

    if (edited) {
        if (tab->is_scratch && tab->scratch_dirty_since <= 0.0) {
            tab->scratch_dirty_since = now_sec;
        }
        note_app_refresh_tab_meta(app, tab);
        note_app_sync_window_title(app);
    }
    if (edited || moved) {
        tab->preferred_x_px = IDX_NONE;
        note_app_ensure_cursor_visible(app, tab);
        app->caret_blink_epoch = now_sec;
        app->caret_visible = 1;
        app->fast_paint.valid = 0;
        app->immediate_redraw = 1;
    }

    note_app_set_status_fmt(app, "Played macro (%d steps)", ms->count);
    return (edited || moved) ? 1 : 0;
}
