#pragma once

/*
 * app/note_agent_diff.h — Agent Control Protocol Commands for Diff / Compare Mode (Pure C11).
 *
 * Included by app/note_agent.h after app/note_agent_ckpt.h.
 * Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NOTE_AGENT_USAGE_CAP = 8192,
};

static void agent_diff_emit_summary(StrBuf *out, const char *tag, const NoteApp *app,
                                    const NoteDiffView *dv) {
    sb_fmt(out, "OK %s hunks=%d added=%d removed=%d modified=%d tab=%d\n",
           tag,
           dv ? dv->hunk_count : 0,
           dv ? dv->stat_added : 0,
           dv ? dv->stat_removed : 0,
           dv ? dv->stat_modified : 0,
           (app && dv) ? app->active_tab : IDX_NONE);
}

static i32 agent_cmd_diff_mode(AgentCtx *c, NoteTab *tab) {
    Str cmd = c->argv[0];
    if (agent_is(cmd, "DIFF_TABS")) {
        i64 ab[2];
        if (!agent_parse_i64_n(c, 1, 2, ab) || ab[0] < 0 || ab[1] < 0 ||
            ab[0] >= (i64)c->app->tab_count || ab[1] >= (i64)c->app->tab_count) {
            return agent_err(c->out, "DIFF_TABS", "invalid tab indices");
        }
        if (c->app->tabs[ab[0]].is_diff || c->app->tabs[ab[1]].is_diff) {
            return agent_err(c->out, "DIFF_TABS", "cannot compare diff tabs");
        }
        if (!note_diff_open_tabs(c->app, (i32)ab[0], (i32)ab[1])) {
            return agent_err(c->out, "DIFF_TABS", "failed to open diff");
        }
        agent_mark_dirty(c->app);
        agent_diff_emit_summary(c->out, "DIFF_TABS", c->app, note_diff_get(c->app));
        return 1;
    }
    if (agent_is(cmd, "DIFF_OPEN")) {
        if (c->argc < NOTE_AGENT_ARG_THREE || c->argv[1].len <= 0 || c->argv[2].len <= 0) {
            return agent_err(c->out, "DIFF_OPEN", "missing file paths");
        }
        const char *left_p = str_to_cstr(c->a, c->argv[1]);
        const char *right_p = str_to_cstr(c->a, c->argv[2]);
        if (!note_diff_open_files(c->app, left_p, right_p)) {
            return agent_err(c->out, "DIFF_OPEN", "failed to open files");
        }
        agent_mark_dirty(c->app);
        agent_diff_emit_summary(c->out, "DIFF_OPEN", c->app, note_diff_get(c->app));
        return 1;
    }
    if (agent_is(cmd, "DIFF_SAVED")) {
        if (!tab) return agent_err(c->out, "DIFF_SAVED", "no active tab");
        if (!note_diff_open_saved(c->app, c->target_tab)) {
            return agent_err(c->out, "DIFF_SAVED", "failed to compare with saved file");
        }
        agent_mark_dirty(c->app);
        agent_diff_emit_summary(c->out, "DIFF_SAVED", c->app, note_diff_get(c->app));
        return 1;
    }
    if (agent_is(cmd, "DIFF_CLIPBOARD")) {
        if (!tab) return agent_err(c->out, "DIFF_CLIPBOARD", "no active tab");
        if (!note_diff_open_clipboard(c->app, c->target_tab)) {
            return agent_err(c->out, "DIFF_CLIPBOARD", "failed to compare with clipboard");
        }
        agent_mark_dirty(c->app);
        agent_diff_emit_summary(c->out, "DIFF_CLIPBOARD", c->app, note_diff_get(c->app));
        return 1;
    }
    if (agent_is(cmd, "DIFF_CLOSE")) {
        i32 closed_tab = note_diff_is_active(c->app) ? c->app->active_tab : IDX_NONE;
        note_diff_close(c->app);
        agent_mark_dirty(c->app);
        sb_fmt(c->out, "OK DIFF_CLOSE tab=%d\n", closed_tab);
        return 1;
    }
    if (agent_is(cmd, "DIFF_NEXT") || agent_is(cmd, "DIFF_PREV")) {
        b32 is_next = agent_is(cmd, "DIFF_NEXT");
        const char *tag = is_next ? "DIFF_NEXT" : "DIFF_PREV";
        if (!note_diff_is_active(c->app)) {
            return agent_err(c->out, tag, "diff mode not active");
        }
        (void)note_diff_step_hunk(c->app, is_next ? 1 : -1);
        const NoteDiffView *dv = note_diff_get(c->app);
        agent_mark_dirty(c->app);
        sb_fmt(c->out, "OK %s hunk=%d count=%d tab=%d\n", tag,
               dv ? diff_hunk_h_to_idx0(dv->cur_hunk) : IDX_NONE, dv ? dv->hunk_count : 0,
               dv ? c->app->active_tab : IDX_NONE);
        return 1;
    }
    if (agent_is(cmd, "DIFF_SET")) {
        i32 unified = IDX_NONE;
        i32 ignore_ws = IDX_NONE;
        i32 changes_only = IDX_NONE;
        for (i32 i = 1; i < c->argc; ++i) {
            Cut kv = str_cut(c->argv[i], '=');
            b32 bv = 0;
            if (!kv.ok || !agent_parse_bool(kv.tail, &bv)) {
                return agent_err(c->out, "DIFF_SET", "invalid option; expected key=0|1");
            }
            if (agent_is(kv.head, "unified")) unified = bv ? 1 : 0;
            else if (agent_is(kv.head, "ignore_ws")) ignore_ws = bv ? 1 : 0;
            else if (agent_is(kv.head, "changes_only")) changes_only = bv ? 1 : 0;
            else return agent_err(c->out, "DIFF_SET", "unknown option");
        }
        note_diff_set_opts(c->app, unified, ignore_ws, changes_only);
        const NoteDiffView *dv = note_diff_get(c->app);
        agent_mark_dirty(c->app);
        sb_fmt(c->out, "OK DIFF_SET unified=%d ignore_ws=%d changes_only=%d hunks=%d tab=%d\n",
               (dv && dv->unified) ? 1 : 0,
               (dv && dv->ignore_ws) ? 1 : 0,
               (dv && dv->changes_only) ? 1 : 0,
               dv ? dv->hunk_count : 0,
               dv ? c->app->active_tab : IDX_NONE);
        return 1;
    }
    if (agent_is(cmd, "DIFF_APPLY")) {
        if (!note_diff_is_active(c->app)) {
            return agent_err(c->out, "DIFF_APPLY", "diff mode not active");
        }
        i64 hunk_idx = 0;
        if (c->argc < NOTE_AGENT_ARG_THREE || !str_parse_i64(c->argv[1], &hunk_idx)) {
            return agent_err(c->out, "DIFF_APPLY", "invalid hunk index");
        }
        b32 ltr = 0;
        const char *dir_s = 0;
        if (agent_is(c->argv[2], "ltr") || agent_is(c->argv[2], "left_to_right")) {
            ltr = 1;
            dir_s = "ltr";
        } else if (agent_is(c->argv[2], "rtl") || agent_is(c->argv[2], "right_to_left")) {
            ltr = 0;
            dir_s = "rtl";
        } else {
            return agent_err(c->out, "DIFF_APPLY", "invalid direction; use ltr or rtl");
        }
        if (!note_diff_apply_hunk(c->app, (i32)hunk_idx, ltr, c->now)) {
            return agent_err(c->out, "DIFF_APPLY", "failed to apply hunk");
        }
        const NoteDiffView *dv = note_diff_get(c->app);
        agent_mark_dirty(c->app);
        sb_fmt(c->out, "OK DIFF_APPLY hunk=%d dir=%s hunks=%d tab=%d\n",
               (i32)hunk_idx, dir_s, dv ? dv->hunk_count : 0,
               dv ? c->app->active_tab : IDX_NONE);
        return 1;
    }
    if (agent_is(cmd, "GET_DIFF_VIEW")) {
        const NoteDiffView *dv = note_diff_get(c->app);
        b32 active = (dv && dv->active) ? 1 : 0;
        sb_fmt(c->out,
               "active=%d\ntab=%d\nunified=%d\nignore_ws=%d\nchanges_only=%d\n"
               "hunks=%d\ncur_hunk=%d\nadded=%d\nremoved=%d\nmodified=%d",
               active,
               active ? c->app->active_tab : IDX_NONE,
               (dv && dv->unified) ? 1 : 0,
               (dv && dv->ignore_ws) ? 1 : 0,
               (dv && dv->changes_only) ? 1 : 0,
               dv ? dv->hunk_count : 0,
               dv ? diff_hunk_h_to_idx0(dv->cur_hunk) : IDX_NONE,
               dv ? dv->stat_added : 0,
               dv ? dv->stat_removed : 0,
               dv ? dv->stat_modified : 0);
        agent_sb_qkv(c->out, "\nleft_title=", dv ? dv->left.title : "");
        agent_sb_qkv(c->out, "\nright_title=", dv ? dv->right.title : "");
        sb_cstr(c->out, "\nOK GET_DIFF_VIEW\n");
        return 1;
    }
    return NOTE_AGENT_UNHANDLED;
}

/* ---- App Settings / CMD / QUIT Handler ---- */

static i32 agent_cmd_app(AgentCtx *c, NoteTab *tab) {
    static const AgentEnumMap kThemes[] = {
        { "dark", THEME_DARK }, { "slate", THEME_DARK }, { "slate_dark", THEME_DARK },
        { "light", THEME_LIGHT }, { "paper", THEME_LIGHT }, { "paper_light", THEME_LIGHT },
        { "midnight", THEME_MIDNIGHT }, { "high_contrast", THEME_HIGH_CONTRAST }, { "hc", THEME_HIGH_CONTRAST },
    };
    static const AgentEnumMap kMargins[] = {
        { "off", NOTE_MARGIN_OFF }, { "auto", NOTE_MARGIN_AUTO }, { "compact", NOTE_MARGIN_COMPACT },
        { "balanced", NOTE_MARGIN_BALANCED }, { "wide", NOTE_MARGIN_WIDE },
    };
    Str cmd = c->argv[0];
    NoteApp *app = c->app;
    if (agent_is(cmd, "QUIT")) {
        c->quit = 1;
        sb_cstr(c->out, "OK QUIT\n");
        return 1;
    }
    if (agent_is(cmd, "CMD")) {
        if (c->argc < 2) return agent_err(c->out, "CMD", "missing command");
        StrBuf jsb = sb_from_buf(arena_push_raw(c->a, char, NOTE_AGENT_CMD_JOIN_CAP), NOTE_AGENT_CMD_JOIN_CAP);
        for (i32 i = 1; i < c->argc; ++i) {
            if (i > 1) sb_char(&jsb, ' ');
            sb_str(&jsb, c->argv[i]);
        }
        NoteCmdId cid = agent_find_cmd_id(str_make(jsb.buf, jsb.len));
        if (cid == CMD_NONE) return agent_err(c->out, "CMD", "unknown command");
        i32 prev_tab = app->active_tab;
        b32 swap_tab = (c->tab_scoped && c->target_tab >= 0 &&
                        c->target_tab < app->tab_count && c->target_tab != prev_tab) ? 1 : 0;
        if (swap_tab) app->active_tab = c->target_tab;
        b32 ok = note_cmd_exec(app, cid, c->now);
        if (swap_tab && app->tab_count > 0) {
            app->active_tab = i32_clamp(0, prev_tab, app->tab_count - 1);
            note_app_sync_window_title(app);
        }
        agent_mark_dirty(app);
        sb_fmt(c->out, ok ? "OK CMD id=%u\n" : "ERR CMD id=%u failed\n", (u32)cid);
        return ok ? 1 : 0;
    }
    b32 is_put_set = agent_is(cmd, "PUT_SETTING");
    if (!agent_is(cmd, "SET") && !is_put_set) return NOTE_AGENT_UNHANDLED;
    const char *set_tag = is_put_set ? "PUT_SETTING" : "SET";
    if (c->argc < NOTE_AGENT_ARG_THREE) return agent_err(c->out, set_tag, "missing key or value");
    Str key = c->argv[1];
    Str val = c->argv[2];
    b32 bv = 0;
    i64 iv = 0;
    f32 fv = 0.0f;
    u32 ev = 0;
    SynLang lang = SYN_LANG_PLAIN;
    b32 lang_auto = 0;
    b32 cfg_dirty = 0;
    b32 ok = 1;
    struct { const char *k1; const char *k2; b32 *dst; } bools[] = {
        { "word_wrap", 0, &app->word_wrap }, { "line_numbers", "show_line_numbers", &app->show_line_numbers },
        { "whitespace", "show_whitespace", &app->show_whitespace }, { "syntax", "syntax_highlight", &app->syntax_highlight },
        { "auto_indent", 0, &app->auto_indent }, { "smart_wrap_selection", 0, &app->smart_wrap_selection },
        { "use_spaces", 0, &app->use_spaces }, { "scroll_smooth", 0, &app->scroll_smooth },
    };
    b32 hit_bool = 0;
    for (isize i = 0; i < countof(bools); ++i) {
        if ((agent_is(key, bools[i].k1) || (bools[i].k2 && agent_is(key, bools[i].k2))) && agent_parse_bool(val, &bv)) {
            *bools[i].dst = bv;
            hit_bool = 1;
            cfg_dirty = 1;
            break;
        }
    }
    if (hit_bool) {
    } else if (agent_is(key, "theme") && agent_parse_enum(val, kThemes, countof(kThemes), THEME_COUNT, &ev)) note_app_set_theme(app, (ThemeId)ev);
    else if ((agent_is(key, "editor_font") || agent_is(key, "code_font")) && val.len > 0) {
        b32 is_code = agent_is(key, "code_font");
        const char *fc = str_to_cstr(c->a, val);
        char *dst = is_code ? app->code_font : app->editor_font;
        if (is_code) note_app_set_code_font(app, fc);
        else note_app_set_editor_font(app, fc);
        if (!cstr_eq(dst, fc)) {
            cstr_copy_cstr(dst, OS_FONT_NAME_CAP, fc);
            note_app_mark_config_dirty(app, 1, c->now);
        }
    } else if (agent_is(key, "font_size") && str_parse_i64(val, &iv)) note_app_set_editor_font_size(app, (i32)iv);
    else if (agent_is(key, "tab_width") && str_parse_i64(val, &iv)) {
        app->tab_width = i32_clamp(NOTE_TAB_MIN, (i32)iv, NOTE_TAB_MAX);
        cfg_dirty = 1;
    } else if ((agent_is(key, "wide_margin") || agent_is(key, "margin")) &&
               agent_parse_enum(val, kMargins, countof(kMargins), NOTE_MARGIN_COUNT, &ev)) note_app_set_margin(app, (NoteMarginMode)ev);
    else if ((agent_is(key, "md_wysiwyg") || agent_is(key, "wysiwyg")) && tab && agent_parse_bool(val, &bv)) {
        tab->md_wysiwyg = bv;
        note_tab_sync_view_id(tab);
        note_app_save_file_pref(app, tab, FPREF_WYSIWYG);
    } else if (agent_is(key, "lang") && tab && agent_parse_lang(val, &lang, &lang_auto)) {
        tab->lang_manual = lang_auto ? 0 : 1;
        tab->custom_lang_id = 0;
        tab->doc_mode_manual = 0;
        note_tab_free_syn_cache(tab);
        if (lang_auto) {
            note_app_clear_file_pref_field(app, tab, FPREF_LANG);
            note_app_refresh_tab_meta(app, tab);
            if (!syn_lang_has_wysiwyg(tab->lang)) {
                tab->md_wysiwyg = 0;
                if (tab->word_mode || tab->view_id == VIEW_MD_HYBRID ||
                    tab->view_id == VIEW_TABLE || tab->view_id == VIEW_HTML_WYSIWYG) {
                    (void)note_tab_set_view(app, tab, VIEW_RAW);
                } else {
                    note_tab_sync_view_id(tab);
                }
            } else {
                note_tab_sync_view_id(tab);
            }
        } else {
            tab->lang = lang;
            if (!syn_lang_has_wysiwyg(tab->lang)) {
                tab->md_wysiwyg = 0;
                if (tab->word_mode || tab->view_id == VIEW_MD_HYBRID ||
                    tab->view_id == VIEW_TABLE || tab->view_id == VIEW_HTML_WYSIWYG) {
                    (void)note_tab_set_view(app, tab, VIEW_RAW);
                } else {
                    note_tab_sync_view_id(tab);
                }
            } else {
                note_tab_sync_view_id(tab);
            }
            note_tab_detect_indent(app, tab);
            note_app_save_file_pref(app, tab, FPREF_LANG | FPREF_WYSIWYG);
        }
        note_doc_mode_sync(tab);
        tab->max_scroll_valid = 0;
        app->fast_paint.valid = 0;
        cfg_dirty = 1;
    } else if (agent_is(key, "restore_session") && agent_parse_bool(val, &bv)) note_app_set_restore_session(app, bv);
    else if (agent_is(key, "agent_ipc") && agent_parse_bool(val, &bv)) note_app_set_agent_ipc(app, bv);
    else if (agent_is(key, "zoom") && str_parse_f32(val, &fv)) {
        app->zoom = f32_clamp(app->tw.zoom_min, fv, app->tw.zoom_max);
        cfg_dirty = 1;
    } else ok = 0;
    if (!ok) return agent_err(c->out, set_tag, "invalid key or value");
    if (cfg_dirty) note_app_mark_config_dirty(app, 0, c->now);
    agent_mark_dirty(app);
    sb_fmt(c->out, "OK %s %.*s\n", set_tag, (i32)key.len, key.cdata);
    return 1;
}

/* ---- Unified Single-Source-of-Truth Command Table (Dispatch + tab=<idx> + HELP + --usage) ---- */

static const AgentCmdSpec kAgentCmds[] = {
    /* files */
    { "NEW", 0, "files", 1, agent_cmd_files, "NEW", "Open a new empty scratch tab", "NEW", "OK NEW tab=<idx>" },
    { "OPEN", "PUT_OPEN", "files", 2, agent_cmd_files, "OPEN <path>", "Open file replacing current tab (alias: PUT_OPEN)", "OPEN notes.md", "OK OPEN tab=<idx>" },
    { "OPEN_NEW", "PUT_OPEN_NEW", "files", 2, agent_cmd_files, "OPEN_NEW <path>", "Open file in a new tab (alias: PUT_OPEN_NEW)", "OPEN_NEW main.c", "OK OPEN_NEW tab=<idx>" },
    { "SAVE", 0, "files", 1, agent_cmd_files, "SAVE", "Save active tab to disk", "SAVE", "OK SAVE" },
    { "SAVE_AS", 0, "files", 2, agent_cmd_files, "SAVE_AS <path>", "Save active tab to a new path", "SAVE_AS /tmp/out.txt", "OK SAVE_AS" },
    { "CLOSE", 0, "files", 1, agent_cmd_files, "CLOSE [idx]", "Close tab by index or active tab", "CLOSE 0", "OK CLOSE tab=<idx>" },
    { "TAB", "PUT_TAB", "files", 1, agent_cmd_files, "TAB <idx>", "Switch active tab (alias: PUT_TAB)", "TAB 1", "OK TAB <idx>" },
    { "PUT_TAB_ORDER", 0, "files", 1, agent_cmd_put_ext, "PUT_TAB_ORDER <from> <to>", "Reorder tab from index to target index", "PUT_TAB_ORDER 2 0", "OK PUT_TAB_ORDER from=<a> to=<b> active=<c>" },
    { "TABS", "GET_TABS", "files", 1, agent_cmd_files, "TABS", "List all open tabs with gen (alias: GET_TABS)", "TABS", "TAB ... lines + OK TABS count=<N>" },
    { "WITH_TAB", 0, "files", 1, 0, "WITH_TAB <idx> <cmd> [args...]", "Execute any command on tab <idx> without switching active tab (or pass tab=<idx>)", "WITH_TAB 1 GET_STATE", "command output for tab <idx>" },
    { "RECENT", 0, "files", 1, agent_cmd_read, "RECENT", "List recent files and scratches", "RECENT", "RECENT ... lines + OK RECENT count=<N>" },
    /* read */
    { "GET_STATE", 0, "read", 1, agent_cmd_get_ext, "GET_STATE", "Inspect active tab, cursor, view, theme, settings, status", "GET_STATE", "key=val lines + OK GET_STATE" },
    { "GET_CURSOR", 0, "read", 1, agent_cmd_get_ext, "GET_CURSOR", "Get cursor byte offset, 1-based line/col, selection", "GET_CURSOR", "cursor/line/col/sel + OK GET_CURSOR" },
    { "GET_LINE", 0, "read", 1, agent_cmd_get_ext, "GET_LINE [line_1based]", "Read single line without line ending", "GET_LINE 1", "DATA_BEGIN..DATA_END + OK GET_LINE line=<L>" },
    { "GET_LINES", 0, "read", 1, agent_cmd_diff_lines, "GET_LINES <start> <end> [numbered=1]", "Read 1-based line range, optionally prefixed with <ln>: ", "GET_LINES 1 20 numbered=1", "DATA_BEGIN..DATA_END + OK GET_LINES start=<S> end=<E> count=<N>" },
    { "GET_VISIBLE", 0, "read", 1, agent_cmd_get_ext, "GET_VISIBLE", "Read currently visible editor lines", "GET_VISIBLE", "top_line/end_line + DATA_BEGIN..DATA_END + OK GET_VISIBLE" },
    { "GET_SCROLL", 0, "read", 1, agent_cmd_get_ext, "GET_SCROLL", "Get vertical and horizontal scroll position", "GET_SCROLL", "top_line/top_subrow/scroll_x + OK GET_SCROLL" },
    { "GET_SELECTION", 0, "read", 1, agent_cmd_read, "GET_SELECTION", "Read selected byte range and text", "GET_SELECTION", "SEL <lo> <hi> + DATA_BEGIN..DATA_END + OK GET_SELECTION" },
    { "GET_MOUSE", 0, "read", 1, agent_cmd_get_ext, "GET_MOUSE", "Get last mouse coordinates and window flag", "GET_MOUSE", "mouse_x/mouse_y/in_window + OK GET_MOUSE" },
    { "GET_IDLE", 0, "read", 1, agent_cmd_get_ext, "GET_IDLE", "Get real user input/edit idle ms, focus & typing state", "GET_IDLE", "idle_ms/edit_idle_ms/focused/typing + OK GET_IDLE" },
    { "GET_WIDGET_TREE", 0, "read", 1, agent_cmd_get_ext, "GET_WIDGET_TREE", "Dump UI widget rects and focus/popover state", "GET_WIDGET_TREE", "DATA_BEGIN..DATA_END + OK GET_WIDGET_TREE" },
    { "GET_FRAME", 0, "read", 2, agent_cmd_get_ext, "GET_FRAME <png_path> [x y w h | editor | toolbar | status | tabs]", "Capture full or cropped UI frame as PNG", "GET_FRAME /tmp/ed.png editor", "OK GET_FRAME path=<p> w=<w> h=<h> bytes=<N>" },
    { "READ", 0, "read", 1, agent_cmd_read, "READ [start_line [end_line]]", "Read full document or 1-based line range (alias: GET_TEXT)", "READ 1 50", "DATA_BEGIN..DATA_END + OK READ bytes=<N>" },
    { "GET_TEXT", 0, "read", 1, agent_cmd_read, "GET_TEXT [start_line [end_line]]", "Read full document or 1-based line range (alias for READ)", "GET_TEXT", "DATA_BEGIN..DATA_END + OK GET_TEXT bytes=<N>" },
    { "READ_BYTES", 0, "read", 1, agent_cmd_read, "READ_BYTES <off> <len>", "Read raw byte slice at offset", "READ_BYTES 0 256", "DATA_BEGIN..DATA_END + OK READ_BYTES offset=<O> bytes=<N>" },
    { "FIND_ALL", 0, "read", 2, agent_cmd_read, "FIND_ALL <query> [case=0|1] [max=N]", "Find all occurrences of query in active tab", "FIND_ALL \"TODO\" case=1", "MATCH lines + OK FIND_ALL count=<N>" },
    { "LIST_COMMANDS", 0, "read", 1, agent_cmd_read, "LIST_COMMANDS", "List all palette/shortcut commands", "LIST_COMMANDS", "CMD lines + OK LIST_COMMANDS count=<N>" },
    /* edit */
    { "CURSOR", 0, "edit", 1, agent_cmd_nav_edit, "CURSOR <off>", "Move cursor to byte offset (alias: PUT_CURSOR)", "CURSOR 0", "OK CURSOR <off>" },
    { "PUT_CURSOR", 0, "edit", 1, agent_cmd_put_ext, "PUT_CURSOR <off>", "Move cursor to byte offset and scroll into view", "PUT_CURSOR 0", "OK PUT_CURSOR cursor=<off>" },
    { "GOTO", 0, "edit", 1, agent_cmd_nav_edit, "GOTO <line> [col]", "Move cursor to 1-based line and column and scroll into view", "GOTO 10 1", "OK GOTO line=<L> col=<C> cursor=<O>" },
    { "SELECT", 0, "edit", 1, agent_cmd_nav_edit, "SELECT <lo> <hi>", "Select byte range [lo, hi]", "SELECT 0 10", "OK SELECT lo=<lo> hi=<hi>" },
    { "SELECT_ALL", 0, "edit", 1, agent_cmd_nav_edit, "SELECT_ALL", "Select entire document", "SELECT_ALL", "OK SELECT_ALL lo=0 hi=<N>" },
    { "SELECT_LINE", 0, "edit", 1, agent_cmd_nav_edit, "SELECT_LINE", "Select current line", "SELECT_LINE", "OK SELECT_LINE lo=<lo> hi=<hi>" },
    { "SELECT_LINES", 0, "edit", 1, agent_cmd_put_ext, "SELECT_LINES <start_line> <end_line>", "Select 1-based inclusive line range (before final newline)", "SELECT_LINES 23 26", "OK SELECT_LINES start=<S> end=<E> lo=<lo> hi=<hi>" },
    { "SELECT_POS", 0, "edit", 1, agent_cmd_put_ext, "SELECT_POS <l0> <c0> <l1> <c1>", "Select between 1-based line/UTF-8 col positions", "SELECT_POS 1 1 2 5", "OK SELECT_POS lo=<lo> hi=<hi>" },
    { "INSERT", 0, "edit", 2, agent_cmd_nav_edit, "INSERT <text>", "Insert text at cursor (replaces selection)", "INSERT \"hello\"", "OK INSERT bytes=<N> cursor=<C>" },
    { "APPEND", 0, "edit", 2, agent_cmd_nav_edit, "APPEND <text>", "Append text to end of document", "APPEND \"\\nmore\"", "OK APPEND bytes=<N> cursor=<C>" },
    { "PUT_TEXT", "SET_TEXT", "edit", 2, agent_cmd_nav_edit, "PUT_TEXT <text>", "Replace entire document text (alias: SET_TEXT)", "PUT_TEXT @5\\nhello", "OK PUT_TEXT bytes=<N> cursor=<C>" },
    { "PUT_LINE", 0, "edit", NOTE_AGENT_ARG_THREE, agent_cmd_put_ext, "PUT_LINE <line_1based> <text>", "Replace contents of a single line", "PUT_LINE 1 \"# Title\"", "OK PUT_LINE line=<L> bytes=<N>" },
    { "PUT_SELECTION", 0, "edit", 2, agent_cmd_put_ext, "PUT_SELECTION <text>", "Replace current selection with text", "PUT_SELECTION \"new\"", "OK PUT_SELECTION bytes=<N> cursor=<C>" },
    { "PUT_BYTES", 0, "edit", NOTE_AGENT_ARG_FOUR, agent_cmd_put_ext, "PUT_BYTES <off> <del_len> <text>", "Replace byte span [off, off+del_len) with text", "PUT_BYTES 0 4 \"int \"", "OK PUT_BYTES off=<O> bytes=<N>" },
    { "PUT_SCROLL", 0, "edit", 1, agent_cmd_put_ext, "PUT_SCROLL <line_1based> [scroll_x]", "Scroll viewport to top line and horizontal offset", "PUT_SCROLL 100 0", "OK PUT_SCROLL top_line=<L> scroll_x=<X>" },
    { "DELETE", 0, "edit", 1, agent_cmd_nav_edit, "DELETE <off> <len>", "Delete len bytes starting at offset", "DELETE 0 5", "OK DELETE deleted=<N>" },
    { "DELETE_SEL", 0, "edit", 1, agent_cmd_nav_edit, "DELETE_SEL", "Delete active selection", "DELETE_SEL", "OK DELETE_SEL deleted=<N>" },
    { "FIND", 0, "edit", 2, agent_cmd_nav_edit, "FIND <q> [case=0|1] [prev=0|1]", "Find and select next or previous match", "FIND \"foo\" case=1", "OK FIND found=0|1 ..." },
    { "REPLACE", 0, "edit", NOTE_AGENT_ARG_THREE, agent_cmd_nav_edit, "REPLACE <q> <r> [case=0|1]", "Replace current match", "REPLACE \"old\" \"new\"", "OK REPLACE replaced=0|1" },
    { "REPLACE_ALL", 0, "edit", NOTE_AGENT_ARG_THREE, agent_cmd_nav_edit, "REPLACE_ALL <q> <r> [case=0|1]", "Replace all matches in document", "REPLACE_ALL \"old\" \"new\"", "OK REPLACE_ALL count=<N>" },
    { "UNDO", 0, "edit", 1, agent_cmd_nav_edit, "UNDO", "Undo last edit or atomic patch group", "UNDO", "OK UNDO applied=0|1" },
    { "REDO", 0, "edit", 1, agent_cmd_nav_edit, "REDO", "Redo last undone edit group", "REDO", "OK REDO applied=0|1" },
    { "PATCH_BEGIN", 0, "edit", 1, agent_cmd_patch, "PATCH_BEGIN", "Start atomic multi-span patch transaction", "PATCH_BEGIN", "OK PATCH_BEGIN" },
    { "SPAN", 0, "edit", NOTE_AGENT_ARG_FIVE, agent_cmd_patch, "SPAN <line> <col0> <col1> <payload>", "Queue 1-based line, 0-based byte col replacement", "SPAN 2 0 3 \"bar\"", "OK SPAN idx=<i> off0=<a0> off1=<a1>" },
    { "SPAN_BYTES", 0, "edit", NOTE_AGENT_ARG_FOUR, agent_cmd_patch, "SPAN_BYTES <off0> <off1> <payload>", "Queue byte-range [off0, off1] replacement", "SPAN_BYTES 10 15 \"world\"", "OK SPAN_BYTES idx=<i> off0=<a0> off1=<a1>" },
    { "PATCH_END", 0, "edit", 1, agent_cmd_patch, "PATCH_END", "Validate, apply all spans descending in 1 undo group", "PATCH_END", "OK PATCH spans=<N> gen=<G> bytes=<B>" },
    { "TOGGLE_CHECKBOX", 0, "edit", 1, agent_cmd_nav_edit, "TOGGLE_CHECKBOX [line_1based]", "Toggle Markdown task checkbox on line", "TOGGLE_CHECKBOX 3", "OK TOGGLE_CHECKBOX line=<L> toggled=0|1" },
    { "EMBED_IMAGE", 0, "edit", 2, agent_cmd_nav_edit, "EMBED_IMAGE <path>", "Insert Markdown image link at cursor", "EMBED_IMAGE img.png", "OK EMBED_IMAGE" },
    /* overlays */
    { "OVERLAY_ADD", "ADD_OVERLAY", "overlays", 1, agent_cmd_overlays, "OVERLAY_ADD <line> [col0 col1] [info|warn|err|hint] [\"<label>\"] [author=<name>]", "Add sticky diagnostic overlay/hint (alias: ADD_OVERLAY)", "OVERLAY_ADD 5 0 8 warn \"Check\" author=\"Helium\"", "OK OVERLAY_ADD idx=<i> count=<N>" },
    { "OVERLAY_MARK_ALL", 0, "overlays", 2, agent_cmd_overlays, "OVERLAY_MARK_ALL <query> [case=0|1] [kind] [\"<label>\"] [author=<name>]", "Highlight all matches with sticky overlays", "OVERLAY_MARK_ALL \"TODO\" warn \"Fix\" author=\"Claude\"", "OK OVERLAY_MARK_ALL count=<N>" },
    { "OVERLAY_REMOVE", 0, "overlays", 1, agent_cmd_overlays, "OVERLAY_REMOVE <idx | author=<name>>", "Remove one overlay by index or all overlays by author", "OVERLAY_REMOVE author=\"Helium\"", "OK OVERLAY_REMOVE [removed=<N>] count=<R>" },
    { "OVERLAY_NEXT", 0, "overlays", 1, agent_cmd_overlays, "OVERLAY_NEXT", "Jump to next overlay", "OVERLAY_NEXT", "OK OVERLAY_NEXT cur=<i> count=<N>" },
    { "OVERLAY_PREV", 0, "overlays", 1, agent_cmd_overlays, "OVERLAY_PREV", "Jump to previous overlay", "OVERLAY_PREV", "OK OVERLAY_PREV cur=<i> count=<N>" },
    { "OVERLAY_GOTO", 0, "overlays", 1, agent_cmd_overlays, "OVERLAY_GOTO <idx>", "Jump to specific overlay index", "OVERLAY_GOTO 0", "OK OVERLAY_GOTO cur=<i> count=<N>" },
    { "OVERLAY_CLEAR", 0, "overlays", 1, agent_cmd_overlays, "OVERLAY_CLEAR", "Clear all overlays", "OVERLAY_CLEAR", "OK OVERLAY_CLEAR" },
    { "GET_OVERLAYS", 0, "overlays", 1, agent_cmd_get_ext, "GET_OVERLAYS", "List all active overlays", "GET_OVERLAYS", "OVERLAY lines + OK GET_OVERLAYS count=<N> cur=<i>" },
    /* input */
    { "INPUT_CLICK", 0, "input", 1, agent_cmd_input, "INPUT_CLICK <x> <y> [left|middle|right]", "Inject synthetic mouse press + next-frame release", "INPUT_CLICK 200 120 left", "OK INPUT_CLICK x=<x> y=<y> btn=<b>" },
    { "INPUT_MOVE", 0, "input", 1, agent_cmd_input, "INPUT_MOVE <x> <y>", "Inject synthetic mouse hover position", "INPUT_MOVE 150 60", "OK INPUT_MOVE x=<x> y=<y>" },
    { "INPUT_SCROLL", 0, "input", 1, agent_cmd_input, "INPUT_SCROLL <dx> <dy>", "Inject synthetic scroll wheel delta (dy > 0 scrolls down, dy < 0 scrolls up)", "INPUT_SCROLL 0 3", "OK INPUT_SCROLL dx=<dx> dy=<dy>" },
    { "INPUT_KEY", 0, "input", 1, agent_cmd_input, "INPUT_KEY <key> [mods]", "Inject key event (mods: ctrl, shift, alt)", "INPUT_KEY S ctrl", "OK INPUT_KEY key=<k> mods=<m>" },
    { "INPUT_TEXT", 0, "input", 2, agent_cmd_input, "INPUT_TEXT <payload>", "Inject UTF-8 text input into focused widget", "INPUT_TEXT \"hello\"", "OK INPUT_TEXT bytes=<N>" },
    /* diff */
    { "MARK", 0, "diff", 1, agent_cmd_diff_lines, "MARK", "Save document diff mark (up to 8 per tab, max 2 MiB)", "MARK", "OK MARK gen=<G> lines=<L> bytes=<B>" },
    { "GET_DIFF", 0, "diff", 1, agent_cmd_diff_lines, "GET_DIFF [since_gen]", "Diff current document against mark (or instant 0 if gen matches)", "GET_DIFF", "OK DIFF from_gen=<g0> to_gen=<g1> changes=<K> + hunks" },
    { "DIFF_TABS", 0, "diff", 1, agent_cmd_diff_mode, "DIFF_TABS <tabA> <tabB>", "Open Diff mode comparing two open tabs", "DIFF_TABS 0 1", "OK DIFF_TABS hunks=<H> added=<A> removed=<R> modified=<M>" },
    { "DIFF_OPEN", 0, "diff", NOTE_AGENT_ARG_THREE, agent_cmd_diff_mode, "DIFF_OPEN <pathA> <pathB>", "Open Diff mode comparing two files on disk", "DIFF_OPEN a.txt b.txt", "OK DIFF_OPEN hunks=<H> added=<A> removed=<R> modified=<M>" },
    { "DIFF_SAVED", 0, "diff", 1, agent_cmd_diff_mode, "DIFF_SAVED", "Compare target tab against its saved version on disk", "DIFF_SAVED", "OK DIFF_SAVED hunks=<H> added=<A> removed=<R> modified=<M>" },
    { "DIFF_CLIPBOARD", 0, "diff", 1, agent_cmd_diff_mode, "DIFF_CLIPBOARD", "Compare target tab against current clipboard text", "DIFF_CLIPBOARD", "OK DIFF_CLIPBOARD hunks=<H> added=<A> removed=<R> modified=<M>" },
    { "DIFF_CLOSE", 0, "diff", 1, agent_cmd_diff_mode, "DIFF_CLOSE", "Exit Diff / Compare mode", "DIFF_CLOSE", "OK DIFF_CLOSE" },
    { "DIFF_NEXT", 0, "diff", 1, agent_cmd_diff_mode, "DIFF_NEXT", "Jump to next diff hunk", "DIFF_NEXT", "OK DIFF_NEXT hunk=<cur> count=<H>" },
    { "DIFF_PREV", 0, "diff", 1, agent_cmd_diff_mode, "DIFF_PREV", "Jump to previous diff hunk", "DIFF_PREV", "OK DIFF_PREV hunk=<cur> count=<H>" },
    { "DIFF_SET", 0, "diff", 1, agent_cmd_diff_mode, "DIFF_SET [unified=0|1] [ignore_ws=0|1] [changes_only=0|1]", "Configure Diff view options", "DIFF_SET unified=1 ignore_ws=1", "OK DIFF_SET unified=<U> ignore_ws=<W> changes_only=<C> hunks=<H>" },
    { "DIFF_APPLY", 0, "diff", 1, agent_cmd_diff_mode, "DIFF_APPLY <hunk_idx> <ltr|rtl>", "Merge diff hunk left-to-right or right-to-left", "DIFF_APPLY 0 ltr", "OK DIFF_APPLY hunk=<i> dir=<d> hunks=<H>" },
    { "GET_DIFF_VIEW", 0, "diff", 1, agent_cmd_diff_mode, "GET_DIFF_VIEW", "Inspect active Diff view state, options, stats and titles", "GET_DIFF_VIEW", "key=val lines + OK GET_DIFF_VIEW" },
    /* checkpoint */
    { "CHECKPOINT", 0, "checkpoint", 1, agent_cmd_ckpt, "CHECKPOINT [tab|app] [name]", "Save tab-level (or app) savepoint with doc, cursor, scroll & overlays", "CHECKPOINT before_edit", "OK CHECKPOINT id=<id> scope=tab tab=<i> gen=<G> bytes=<B> name=\"<n>\"" },
    { "CHECKPOINT_APP", 0, "checkpoint", 1, agent_cmd_ckpt, "CHECKPOINT_APP [name]", "Save whole-app savepoint (all tabs, overlays, view settings)", "CHECKPOINT_APP workspace", "OK CHECKPOINT_APP id=<id> scope=app tabs=<N> active=<A> bytes=<B> name=\"<n>\"" },
    { "RESTORE", 0, "checkpoint", 1, agent_cmd_ckpt, "RESTORE [name|id]", "Restore tab savepoint (undoable) or app savepoint if matched", "RESTORE before_edit", "OK RESTORE id=<id> scope=tab tab=<i> bytes=<B>" },
    { "RESTORE_APP", 0, "checkpoint", 1, agent_cmd_ckpt, "RESTORE_APP [name|id]", "Restore whole-app savepoint (tabs, docs, overlays, view settings)", "RESTORE_APP workspace", "OK RESTORE_APP id=<id> tabs=<N> active=<A>" },
    { "CHECKPOINTS", "GET_CHECKPOINTS", "checkpoint", 1, agent_cmd_ckpt, "CHECKPOINTS", "List saved tab and app checkpoints (alias: GET_CHECKPOINTS)", "CHECKPOINTS", "CKPT lines + OK CHECKPOINTS count=<N>" },
    { "CHECKPOINT_DROP", "DROP_CHECKPOINT", "checkpoint", 1, agent_cmd_ckpt, "CHECKPOINT_DROP <name|id|all>", "Delete matching checkpoint or all (alias: DROP_CHECKPOINT)", "CHECKPOINT_DROP all", "OK CHECKPOINT_DROP dropped=<N> remaining=<R>" },
    /* settings */
    { "SET", "PUT_SETTING", "settings", NOTE_AGENT_ARG_THREE, agent_cmd_app, "SET <key> <val>", "Change setting (alias: PUT_SETTING)", "SET theme light", "OK SET <key>" },
    { "CMD", 0, "settings", 2, agent_cmd_app, "CMD <id|label>", "Execute built-in command by id or label", "CMD \"Toggle Word Wrap\"", "OK CMD id=<id>" },
    { "HELP", 0, "settings", 1, agent_cmd_help, "HELP [category|command]", "Show progressive command help", "HELP edit", "help text + OK HELP" },
    { "GET_MEM", 0, "read", 1, agent_cmd_get_ext, "GET_MEM", "Report live OS RSS/Private/Peak RAM and per-subsystem memory breakdown", "GET_MEM", "key=val lines + OK GET_MEM rss_bytes=<R> private_bytes=<P> peak_rss_bytes=<H>" },
    { "MEM_TRIM", 0, "settings", 1, agent_cmd_get_ext, "MEM_TRIM", "Release unused heap arenas back to the OS and report RSS before/after", "MEM_TRIM", "OK MEM_TRIM before=<B> after=<A>" },
    { "QUIT", 0, "settings", 1, agent_cmd_app, "QUIT", "Request NoteDesk exit", "QUIT", "OK QUIT" },
    /* plugins */
    { "GET_PLUGINS", 0, "plugins", 1, agent_cmd_plugins, "GET_PLUGINS", "List discovered WASM, native, and auto-compiled C plugins with runtime state", "GET_PLUGINS", "PLUGIN lines + OK GET_PLUGINS count=<N>" },
    { "GET_PLUGIN_ERRORS", 0, "plugins", 1, agent_cmd_plugins, "GET_PLUGIN_ERRORS", "List structured plugin error log entries (compile, load, trap, crash, timeout)", "GET_PLUGIN_ERRORS", "ERROR lines + OK GET_PLUGIN_ERRORS count=<N>" },
    { "PLUGIN_CALL", 0, "plugins", NOTE_AGENT_ARG_FOUR, agent_cmd_plugins, "PLUGIN_CALL <name> <op> [payload]", "Invoke an enabled plugin operation with optional payload", "PLUGIN_CALL upper transform \"hello\"", "DATA_BEGIN..DATA_END + OK PLUGIN_CALL bytes=<N>" },
    { "PLUGIN_RELOAD", 0, "plugins", 2, agent_cmd_plugins, "PLUGIN_RELOAD <name|all>", "Reload one plugin (recompiling .c if changed) or rescan all plugins", "PLUGIN_RELOAD upper", "OK PLUGIN_RELOAD name=<name>" },
    { "PLUGIN_ENABLE", 0, "plugins", NOTE_AGENT_ARG_THREE, agent_cmd_plugins, "PLUGIN_ENABLE <name> <0|1>", "Enable or disable a discovered plugin", "PLUGIN_ENABLE upper 1", "OK PLUGIN_ENABLE name=<name> enabled=<0|1>" },
    { "PLUGIN_UNQUARANTINE", 0, "plugins", 2, agent_cmd_plugins, "PLUGIN_UNQUARANTINE <name>", "Clear quarantine and trap counter for a faulted plugin", "PLUGIN_UNQUARANTINE upper", "OK PLUGIN_UNQUARANTINE name=<name>" },
    { "PLUGIN_CLEAR_ERRORS", 0, "plugins", 1, agent_cmd_plugins, "PLUGIN_CLEAR_ERRORS", "Clear the 64-entry plugin diagnostics error log", "PLUGIN_CLEAR_ERRORS", "OK PLUGIN_CLEAR_ERRORS" },
    { "RUN_TASK", 0, "plugins", 2, agent_cmd_plugins, "RUN_TASK [cmd_override [err_fmt]]", "Run configured filetype task or custom command and attach compiler error overlays", "RUN_TASK \"cc -fsyntax-only {file}\"", "OK RUN_TASK overlays=<N> status=\"<msg>\"" },
};

static const AgentCmdSpec *agent_cmd_table(isize *out_count) {
    if (out_count) *out_count = countof(kAgentCmds);
    return kAgentCmds;
}

static const AgentCmdSpec *agent_find_cmd_spec(Str name) {
    for (isize i = 0; i < countof(kAgentCmds); ++i) {
        if (agent_is(name, kAgentCmds[i].name) ||
            (kAgentCmds[i].alias && agent_is(name, kAgentCmds[i].alias))) {
            return &kAgentCmds[i];
        }
    }
    return 0;
}

static inline Str note_agent_usage_text(void) {
    static char s_buf[NOTE_AGENT_USAGE_CAP];
    static isize s_len = 0;
    if (s_len > 0) return str_make(s_buf, s_len);
    static const struct { const char *cat; const char *hdr; } kSec[] = {
        { "files", "FILES & TABS" }, { "read", "INSPECTION (GET_* & READ)" },
        { "edit", "NAVIGATION, EDITING & PATCH" }, { "diff", "COMPARE / DIFF MODE" },
        { "checkpoint", "SAVEPOINTS / CHECKPOINTS" }, { "input", "SYNTHETIC INPUT" },
        { "overlays", "LIVE OVERLAYS" }, { "settings", "SETTINGS & COMMANDS" },
    };
    StrBuf sb = sb_from_buf(s_buf, (isize)sizeof(s_buf));
    sb_cstr(&sb,
            "NoteDesk — Pure C11 Native Notepad & Agent-Controllable Editor\n\n"
            "USAGE:\n  notedesk [options] [file ...]\n\n"
            "CLI FLAGS:\n"
            "  -h, --help, --usage        Print this CLI and Agent Protocol reference and exit\n"
            "  --ctl[=<endpoint>] [cmd]   Send IPC command(s) to live NoteDesk and exit (no GUI;\n"
            "                             optional --endpoint <path>; @- substitutes raw stdin)\n"
            "  --agent                    Headless stdin/stdout agent control loop (no GUI;\n"
            "                             send END on its own line to flush a batch)\n"
            "  --agent-ipc[=<endpoint>]   Force-enable or override live IPC endpoint (enabled by default;\n"
            "                             toggle in Settings or config.ini agent_ipc = 0|1)\n"
            "  --no-agent-ipc             Disable the live IPC agent server for this session\n"
            "  --diff <fileA> <fileB>     Launch directly in side-by-side Diff / Compare mode\n"
            "  --bench-startup[=<path>]   Measure TTU startup timings and exit\n"
            "  --prof=<path>              Write Spall profiling trace\n\n"
            "AGENT PROTOCOL FRAMING:\n"
            "  - Commands separated by ';' or '\\n'; send END on its own line to flush a batch\n"
            "    (stdin stays open across batches until QUIT or EOF); use 'HELP [topic]' for details.\n"
            "  - \"...\" escapes \\n/\\r/\\t/\\\"/\\\\; '...' ('' -> ') and r\"...\" disable backslash escaping.\n"
            "  - Raw/binary literal: @<bytes>\\n<exact bytes> (zero escaping, up to 16 MB; --ctl accepts @-).\n"
            "  - Target any tab: prefix 'WITH_TAB <idx> <cmd...>' or pass 'tab=<idx>'.\n"
            "  - Read-outs: DATA_BEGIN <bytes>\\n<payload>\\nDATA_END\\n; status: OK/ERR <CMD> ...\n");
    for (isize si = 0; si < countof(kSec); ++si) {
        sb_fmt(&sb, "\n%s:\n", kSec[si].hdr);
        for (isize i = 0; i < countof(kAgentCmds); ++i) {
            if (!cstr_eq(kAgentCmds[i].cat, kSec[si].cat)) continue;
            if (kAgentCmds[i].alias) sb_fmt(&sb, "  %s (alias: %s)\n", kAgentCmds[i].syntax, kAgentCmds[i].alias);
            else sb_fmt(&sb, "  %s\n", kAgentCmds[i].syntax);
        }
    }
    sb_cstr(&sb,
            "\nSET KEYS:\n"
            "  theme, editor_font, code_font, font_size, word_wrap, line_numbers, whitespace,\n"
            "  syntax, auto_indent, use_spaces, tab_width, scroll_smooth, wide_margin,\n"
            "  md_wysiwyg, lang, restore_session, agent_ipc, zoom\n\n"
            "EXAMPLES:\n"
            "  notedesk --ctl \"GET_STATE\"\n"
            "  printf 'raw; text\\n' | notedesk --ctl \"PUT_TEXT @-\"\n"
            "  notedesk --ctl \"GET_FRAME /tmp/ed.png editor\"\n"
            "  printf 'OPEN notes.md; MARK; PUT_LINE 1 \"# New\"; GET_DIFF; END\\n' | notedesk --agent\n");
    s_len = sb.len;
    return str_make(s_buf, s_len);
}
