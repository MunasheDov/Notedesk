#pragma once

/*
 * app/note_agent_ext.h — Extended Agent GET/PUT, Live Overlays, Widget Tree,
 * Frame Capture & CLI/Protocol Usage Reference (Pure C11).
 *
 * Included by app/note_agent.h. Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

enum {
    NOTE_AGENT_ARG_SIX       = 6,
    NOTE_AGENT_OVL_KINDS     = 4,
    NOTE_AGENT_VIS_FALLBACK  = 30,
    NOTE_AGENT_TREE_CAP      = 32768,
    NOTE_AGENT_CAP_DEF_W     = 1280,
    NOTE_AGENT_CAP_DEF_H     = 720,
    NOTE_AGENT_CAP_MIN_W     = 320,
    NOTE_AGENT_CAP_MIN_H     = 200,
    NOTE_AGENT_CAP_MAX_DIM   = 4096,
};

void note_mem_trim_caches(NoteApp *app);

static const char *agent_focus_name(NoteFocusKind fk) {
    static const char *const kNames[] = {
        [FOCUS_EDITOR] = "editor", [FOCUS_FIND] = "find", [FOCUS_REPLACE] = "replace",
        [FOCUS_GOTO] = "goto", [FOCUS_FONT_SEARCH] = "font_search",
        [FOCUS_UPDATER_URL] = "updater_url", [FOCUS_PALETTE] = "palette",
        [FOCUS_KEYBIND_SEARCH] = "keybind_search", [FOCUS_UPDATER_FALLBACK] = "updater_fallback",
        [FOCUS_SEARCH_PANEL] = "search_panel", [FOCUS_LINK_LABEL] = "link_label",
        [FOCUS_LINK_URL] = "link_url", [FOCUS_COMMENT] = "comment",
        [FOCUS_ADDRESS] = "address", [FOCUS_LANG_SEARCH] = "lang_search",
        [FOCUS_SESSION_NAME] = "session_name", [FOCUS_CONSOLE] = "console",
    };
    return (fk < (NoteFocusKind)countof(kNames) && kNames[fk]) ? kNames[fk] : "unknown";
}

static const char *agent_popover_name(NotePopoverKind pk) {
    static const char *const kNames[] = {
        [POP_NONE] = "none", [POP_SETTINGS] = "settings", [POP_TOOLS] = "tools",
        [POP_RECENT] = "recent", [POP_LANG] = "lang", [POP_EOL] = "eol",
        [POP_UPDATER] = "updater", [POP_CONFIRM_CLOSE] = "confirm_close",
        [POP_CONTEXT] = "context", [POP_INDENT] = "indent", [POP_HELP] = "help",
        [POP_PALETTE] = "palette", [POP_KEYBINDS] = "keybinds",
        [POP_MENU_FILE] = "menu_file", [POP_MENU_EDIT] = "menu_edit",
        [POP_MENU_VIEW] = "menu_view", [POP_MENU_HELP] = "menu_help",
        [POP_CHANGELOG] = "changelog", [POP_COMPARE] = "compare",
        [POP_LINK] = "link", [POP_COMMENT] = "comment", [POP_HISTORY] = "history",
        [POP_PLUGINS] = "plugins", [POP_THEME_STUDIO] = "theme_studio",
        [POP_MODE] = "mode", [POP_ABOUT] = "about", [POP_EXPORT] = "export",
        [POP_FIRST_RUN] = "first_run", [POP_SESSIONS] = "sessions",
        [POP_MARGIN] = "margin", [POP_NAV_HIST] = "nav_hist",
        [POP_ENCODING] = "encoding",
    };
    return (pk < (NotePopoverKind)countof(kNames) && kNames[pk]) ? kNames[pk] : "unknown";
}

static const char *agent_ovl_kind_name(NoteOverlayKind k) {
    static const char *const kNames[NOTE_AGENT_OVL_KINDS] = { "info", "warn", "err", "hint" };
    return (k < (NoteOverlayKind)NOTE_AGENT_OVL_KINDS) ? kNames[k] : "info";
}

static b32 agent_ovl_matches_tab(const NoteApp *app, const NoteOverlay *o, i32 tab_idx) {
    i32 o_ti = tab_h_to_idx0(o->tab);
    return (o_ti == tab_idx) || (o_ti < 0 && tab_idx == app->active_tab);
}

static b32 agent_ensure_overlays(NoteApp *app) {
    if (!app) return 0;
    if (!app->overlays && app->perm.cur) {
        app->overlays = arena_push(&app->perm, NoteOverlay, NOTE_MAX_OVERLAYS);
        app->overlay_count = 0;
        app->overlay_cur = overlay_h_nil();
    }
    return app->overlays != 0;
}

static isize agent_emit_str_data(StrBuf *out, Str payload) {
    isize avail = (out->cap > out->len + NOTE_AGENT_FRAME_RESERVE)
                      ? (out->cap - out->len - NOTE_AGENT_FRAME_RESERVE)
                      : 0;
    isize n = isize_clamp(0, payload.len, avail);
    sb_fmt(out, "DATA_BEGIN %lld\n", (i64)n);
    if (n > 0 && out->buf && out->len + n < out->cap) {
        mem_copy(out->buf + out->len, payload.data, (usize)n);
        out->len += n;
        out->buf[out->len] = 0;
    }
    sb_cstr(out, "\nDATA_END\n");
    return n;
}

static i64 agent_line_bounds_1based(const NoteDoc *doc, i64 line_1based, i64 *out_ls, i64 *out_le) {
    i64 total = doc_total_lines(doc);
    i64 li = i64_clamp(0, line_1based - 1, (total > 0) ? (total - 1) : 0);
    doc_line_bounds(doc, li, out_ls, out_le, 0);
    return li;
}

static void agent_tree_rect(StrBuf *tb, const char *indent, const char *name, Rect r) {
    sb_fmt(tb, "%s%s rect=(%d,%d,%d,%d)\n", indent, name, r.x, r.y, r.w, r.h);
}

static void agent_tree_rect_opt(StrBuf *tb, const char *indent, const char *name, Rect r) {
    if (r.w > 0 && r.h > 0) agent_tree_rect(tb, indent, name, r);
}

static void agent_build_widget_tree(const NoteApp *app, const NoteTab *tab, StrBuf *tb) {
    const ChromeAnchors *ca = &app->anchors;
    const NoteAppV3State *v3 = note_app_v3_get(app);
    i32 ww = (app->last_win_w > 0) ? app->last_win_w : app->saved_win.w;
    i32 wh = (app->last_win_h > 0) ? app->last_win_h : app->saved_win.h;

    const char *pop_name = note_kbd_assign_is_open(app) ? "kbd_assign" : agent_popover_name(app->popover);
    sb_fmt(tb, "WINDOW w=%d h=%d dpi=%.2f zoom=%.2f focus=%s popover=%s distraction_free=%d\n",
           ww, wh, (f64)app->dpi_scale, (f64)app->zoom,
           agent_focus_name(app->focus), pop_name,
           app->distraction_free ? 1 : 0);

    sb_fmt(tb, "  TAB_BAR rect=(0,0,%d,%d) count=%d active=%d tab_list_open=%d\n",
           ww, ca->tabs_h, app->tab_count, app->active_tab, (v3 && v3->tab_list_open) ? 1 : 0);
    if (v3) {
        agent_tree_rect_opt(tb, "    ", "tab_scroll_l", v3->tab_scroll_l_rect);
        agent_tree_rect_opt(tb, "    ", "tab_scroll_r", v3->tab_scroll_r_rect);
        agent_tree_rect_opt(tb, "    ", "tab_list_btn", v3->tab_list_btn_rect);
    }
    for (i32 i = 0; i < app->tab_count; ++i) {
        const NoteTab *t = &app->tabs[i];
        const NoteTabV3Ext *tv3 = note_tab_v3_get(t);
        Rect tr = ca->tab_rects[i];
        Str lang = syn_lang_label(t->lang);
        sb_fmt(tb, "    TAB[%d] rect=(%d,%d,%d,%d) active=%d scratch=%d dirty=%d pinned=%d lang=%.*s(%s)",
               i, tr.x, tr.y, tr.w, tr.h, (i == app->active_tab) ? 1 : 0,
               t->is_scratch ? 1 : 0, t->doc.dirty ? 1 : 0, (tv3 && tv3->pinned) ? 1 : 0,
               (i32)lang.len, lang.cdata, t->lang_manual ? "manual" : "auto");
        agent_sb_qkv(tb, " title=", t->display_title);
        agent_sb_qkv(tb, " path=", t->path);
        sb_char(tb, '\n');
    }

    sb_fmt(tb, "  TOOLBAR rect=(0,%d,%d,%d)\n", ca->tabs_h, ww, ca->tool_h);
    agent_tree_rect(tb, "    ", "settings_btn", ca->settings_btn);
    agent_tree_rect(tb, "    ", "tools_btn", ca->tools_btn);
    agent_tree_rect(tb, "    ", "recent_btn", ca->recent_btn);
    agent_tree_rect(tb, "    ", "menu_file_btn", ca->menu_file_btn);
    agent_tree_rect(tb, "    ", "menu_edit_btn", ca->menu_edit_btn);
    agent_tree_rect(tb, "    ", "menu_view_btn", ca->menu_view_btn);
    agent_tree_rect(tb, "    ", "menu_help_btn", ca->menu_help_btn);
    agent_tree_rect(tb, "    ", "nav_back_btn", app->nav_back_btn);
    agent_tree_rect(tb, "    ", "nav_fwd_btn", app->nav_fwd_btn);
    agent_tree_rect(tb, "    ", "addr_bar", app->addr_bar_rect);
    agent_tree_rect(tb, "    ", "mode_pill_btn", app->mode_pill_btn);
    if (v3) agent_tree_rect_opt(tb, "    ", "preview_btn", v3->preview_btn_rect);

    if (app->find_open || app->replace_open || app->goto_open || ca->find_h > 0) {
        const char *mode = app->goto_open ? "goto" : (app->replace_open ? "find_replace" : "find");
        i32 fy = ca->tabs_h + ca->tool_h;
        sb_fmt(tb, "  FIND_BAR mode=%s rect=(0,%d,%d,%d) case=%d matches=%d",
               mode, fy, ww, ca->find_h, app->find_case_sensitive ? 1 : 0, app->find_match_count);
        if (app->goto_open) {
            agent_sb_qkv(tb, " input=", app->goto_box.buf);
        } else {
            agent_sb_qkv(tb, " query=", app->find_box.buf);
            if (app->replace_open) agent_sb_qkv(tb, " replace=", app->replace_box.buf);
        }
        sb_char(tb, '\n');
    }

    i64 vis_s = app->last_vis_start_line;
    i64 vis_e = app->last_vis_end_line;
    Rect ed_r = (v3 && v3->last_editor_rect.w > 0 && v3->last_editor_rect.h > 0)
                    ? v3->last_editor_rect : ca->editor_rect;
    sb_fmt(tb, "  EDITOR rect=(%d,%d,%d,%d) vis_lines=%lld..%lld top_line=%lld scroll_x=%d\n",
           ed_r.x, ed_r.y, ed_r.w, ed_r.h,
           (i64)(vis_s + 1), (i64)(vis_e + 1),
           (i64)(tab ? tab->top_line : 0), tab ? tab->scroll_x : 0);
    if (v3) {
        if (app->show_dir_browser) agent_tree_rect_opt(tb, "  ", "sidebar", v3->last_sidebar_rect);
        agent_tree_rect_opt(tb, "  ", "outline", v3->outline_rect);
        agent_tree_rect_opt(tb, "  ", "console", v3->console_rect);
        Rect dock_r = ((app->show_search_panel || app->show_reveal_codes) &&
                       v3->last_dock_rect.w > 0 && v3->last_dock_rect.h > 0)
                          ? v3->last_dock_rect
                          : (note_console_is_open(app) ? v3->console_rect : rect_make(0, 0, 0, 0));
        agent_tree_rect_opt(tb, "  ", "dock", dock_r);
        if (app->popover != POP_NONE) agent_tree_rect_opt(tb, "  ", "popover_rect", v3->last_pop_rect);
    }

    i32 sy = i32_max(0, wh - ca->status_h);
    sb_fmt(tb, "  STATUS_BAR rect=(0,%d,%d,%d)\n", sy, ww, ca->status_h);
    Rect enc_r = (v3 && v3->encoding_btn_rect.w > 0 && v3->encoding_btn_rect.h > 0)
                     ? v3->encoding_btn_rect : ca->enc_btn;
    agent_tree_rect_opt(tb, "    ", "encoding_btn", enc_r);
    agent_tree_rect(tb, "    ", "lang_btn", ca->lang_btn);
    agent_tree_rect(tb, "    ", "eol_btn", ca->eol_btn);
    agent_tree_rect(tb, "    ", "indent_btn", ca->indent_btn);
    agent_tree_rect(tb, "    ", "updater_btn", ca->updater_btn);
    if (app->overlay_count > 0) {
        agent_tree_rect(tb, "    ", "overlay_prev_btn", ca->overlay_prev_btn);
        agent_tree_rect(tb, "    ", "overlay_next_btn", ca->overlay_next_btn);
        agent_tree_rect(tb, "    ", "overlay_clear_btn", ca->overlay_clear_btn);
    }

    sb_fmt(tb, "  OVERLAYS count=%d cur=%d\n", app->overlay_count, overlay_h_to_idx0(app->overlay_cur));
}

static i32 agent_cmd_get_ext(AgentCtx *c, NoteTab *tab) {
    Str cmd = c->argv[0];
    if (agent_is(cmd, "GET_STATE")) {
        const NoteApp *app = c->app;
        if (tab) note_tab_sync_view_id(tab);
        const NoteDoc *cdoc = tab ? note_html_wy_active_doc(tab) : 0;
        i64 cur = cdoc ? cdoc->cursor : 0;
        i64 slo = cur;
        i64 shi = cur;
        if (cdoc) (void)doc_sel_range(cdoc, &slo, &shi);
        Str lang = tab ? syn_lang_label(tab->lang) : STR("Plain Text");
        Str margin = note_margin_mode_label(app->wide_margin);
        const char *view_s = note_view_slug(tab ? (tab->is_diff ? VIEW_DIFF : tab->view_id) : VIEW_RAW);
        sb_fmt(c->out, "active_tab=%d\ntab=%d\ntab_count=%d", app->active_tab, c->target_tab, app->tab_count);
        agent_sb_qkv(c->out, "\npath=", tab ? tab->path : "");
        agent_sb_qkv(c->out, "\ntitle=", tab ? tab->display_title : "");
        sb_fmt(c->out,
               "\ndirty=%d\nscratch=%d\ngen=%llu\nlines=%lld\nbytes=%lld\ncursor=%lld\nline=%lld\ncol=%lld"
               "\nsel_lo=%lld\nsel_hi=%lld\nlang=%.*s\nmd_wysiwyg=%d\nview=%s\nword_mode=%d\noutline=%d"
               "\nreveal_codes=%d\ncursors=%d\ntheme=%s",
               (tab && (tab->doc.dirty || note_sqlite_pending_count(tab) > 0)) ? 1 : 0,
               (tab && tab->is_scratch) ? 1 : 0,
               (u64)(tab ? tab->doc.edit_gen : 0),
               (i64)(tab ? doc_total_lines(&tab->doc) : 0), (i64)(tab ? tab->doc.total_bytes : 0),
               (i64)cur, (i64)(cdoc ? doc_line_from_offset(cdoc, cur) + 1 : 0),
               (i64)(cdoc ? doc_col_from_offset(cdoc, cur) + 1 : 0), (i64)slo, (i64)shi,
               (i32)lang.len, lang.cdata, (tab && tab->md_wysiwyg) ? 1 : 0,
               view_s ? view_s : "raw", (tab && tab->word_mode) ? 1 : 0,
               app->show_outline ? 1 : 0, app->show_reveal_codes ? 1 : 0,
               tab ? note_mc_count(tab) : 0, note_app_theme(app)->id);
        agent_sb_qkv(c->out, "\neditor_font=", app->editor_font);
        agent_sb_qkv(c->out, "\ncode_font=", app->code_font);
        sb_fmt(c->out,
               "\nfont_size=%d\nword_wrap=%d\nline_numbers=%d\nwhitespace=%d\nwide_margin=%.*s"
               "\nrestore_session=%d\nagent_ipc=%d\ndistraction_free=%d\nidle_ms=%lld",
               app->editor_font_size, app->word_wrap ? 1 : 0, app->show_line_numbers ? 1 : 0,
               app->show_whitespace ? 1 : 0, (i32)margin.len, margin.cdata,
               app->restore_session ? 1 : 0, app->agent_ipc_enabled ? 1 : 0,
               app->distraction_free ? 1 : 0, (i64)agent_idle_ms(app, c->now));
        agent_sb_qkv(c->out, "\nstatus=", app->status_msg);
        sb_cstr(c->out, "\nOK GET_STATE\n");
        return 1;
    }
    if (agent_is(cmd, "GET_MEM")) {
        NoteMemSnapshot ms = {0};
        note_mem_snapshot(c->app, &ms);
        note_mem_format_kv(&ms, c->out);
        sb_fmt(c->out, "OK GET_MEM rss_bytes=%llu private_bytes=%llu peak_rss_bytes=%llu\n",
               ms.os_rss_bytes, ms.os_private_bytes, ms.os_peak_rss_bytes);
        return 1;
    }
    if (agent_is(cmd, "MEM_TRIM")) {
        OS_MemInfo before = {0};
        OS_MemInfo after = {0};
        (void)os_mem_info(&before);
        note_mem_trim_caches(c->app);
        (void)os_mem_info(&after);
        sb_fmt(c->out, "OK MEM_TRIM before=%llu after=%llu\n", before.rss_bytes, after.rss_bytes);
        return 1;
    }
    if (agent_is(cmd, "GET_FRAME")) {
        if (c->argc < 2 || c->argv[1].len <= 0) return agent_err(c->out, "GET_FRAME", "missing path");
        if (c->argc != 2 && c->argc != NOTE_AGENT_ARG_THREE && c->argc != NOTE_AGENT_ARG_SIX) {
            return agent_err(c->out, "GET_FRAME", "invalid arguments");
        }
        const char *path = str_to_cstr(c->a, c->argv[1]);
        Rect crop = {0};
        const Rect *crop_ptr = 0;
        if (c->argc == NOTE_AGENT_ARG_THREE) {
            Str reg = c->argv[2];
            if (!agent_is(reg, "editor") && !agent_is(reg, "toolbar") &&
                !agent_is(reg, "status") && !agent_is(reg, "tabs")) {
                return agent_err(c->out, "GET_FRAME", "unknown region");
            }
        } else if (c->argc == NOTE_AGENT_ARG_SIX) {
            i64 cr[NOTE_AGENT_ARG_FOUR];
            if (!agent_parse_i64_n(c, 2, NOTE_AGENT_ARG_FOUR, cr) || cr[2] <= 0 || cr[NOTE_AGENT_ARG_THREE] <= 0) {
                return agent_err(c->out, "GET_FRAME", "invalid crop rect");
            }
            crop = rect_make((i32)cr[0], (i32)cr[1], (i32)cr[2], (i32)cr[NOTE_AGENT_ARG_THREE]);
            crop_ptr = &crop;
        }
        const u32 *src_px = c->live_px;
        i32 src_w = c->live_w;
        i32 src_h = c->live_h;
        u32 *tmp_px = 0;
        b32 was_imm = c->app->immediate_redraw ? 1 : 0;
        b32 need_fresh = was_imm ||
                         (c->argc == NOTE_AGENT_ARG_THREE &&
                          (!src_px || src_w <= 0 || src_h <= 0) &&
                          c->app->anchors.editor_rect.w <= 0);
        if (need_fresh) {
            i32 rw = (src_w >= NOTE_AGENT_CAP_MIN_W)
                         ? src_w
                         : ((c->app->saved_win.w >= NOTE_AGENT_CAP_MIN_W)
                                ? c->app->saved_win.w : NOTE_AGENT_CAP_DEF_W);
            i32 rh = (src_h >= NOTE_AGENT_CAP_MIN_H)
                         ? src_h
                         : ((c->app->saved_win.h >= NOTE_AGENT_CAP_MIN_H)
                                ? c->app->saved_win.h : NOTE_AGENT_CAP_DEF_H);
            rw = i32_clamp(NOTE_AGENT_CAP_MIN_W, rw, NOTE_AGENT_CAP_MAX_DIM);
            rh = i32_clamp(NOTE_AGENT_CAP_MIN_H, rh, NOTE_AGENT_CAP_MAX_DIM);
            tmp_px = (u32 *)os_mem_calloc((usize)rw * (usize)rh, sizeof(u32));
            if (tmp_px) {
                SwCanvas cv;
                canvas_init(&cv, tmp_px, rw, rh);
                cv.img_cache = c->app->img_scale_cache;
                OS_Input *ri = arena_push(c->a, OS_Input, 1);
                ri->win_w = rw;
                ri->win_h = rh;
                ri->visible = 1;
                ri->focused = 1;
                ri->mouse_x = IDX_NONE;
                ri->mouse_y = IDX_NONE;
                ri->exposed = 1;
                ri->refresh_hz = OS_HZ_DEFAULT;
                b32 prev_skip = c->app->skip_bg_in_render;
                c->app->skip_bg_in_render = 1;
                c->app->fast_paint.valid = 0;
                c->app->pop_fast_paint.valid = 0;
                (void)note_app_update_and_render(c->app, ri, &cv, c->now);
                c->app->skip_bg_in_render = prev_skip;
                c->app->fast_paint.valid = 0;
                c->app->pop_fast_paint.valid = 0;
                if (was_imm) c->app->immediate_redraw = 1;
                src_px = tmp_px;
                src_w = rw;
                src_h = rh;
            }
        }
        if (c->argc == NOTE_AGENT_ARG_THREE) {
            Str reg = c->argv[2];
            if (agent_is(reg, "editor")) crop = c->app->anchors.editor_rect;
            else if (agent_is(reg, "toolbar")) crop = c->app->anchors.toolbar_rect;
            else if (agent_is(reg, "status")) crop = c->app->anchors.status_rect;
            else crop = c->app->anchors.tabs_rect;
            crop_ptr = &crop;
        }
        i32 w = 0;
        i32 h = 0;
        isize bytes = 0;
        b32 ok = note_app_save_frame_png_rect(c->app, src_px, src_w, src_h, crop_ptr,
                                              path, &w, &h, &bytes);
        if (tmp_px) os_mem_free(tmp_px);
        if (!ok) {
            return agent_err(c->out, "GET_FRAME", "failed to save png");
        }
        sb_fmt(c->out, "OK GET_FRAME path=%s w=%d h=%d bytes=%lld\n", path, w, h, (i64)bytes);
        return 1;
    }
    if (agent_is(cmd, "GET_WIDGET_TREE")) {
        char *buf = arena_push_raw(c->a, char, NOTE_AGENT_TREE_CAP);
        if (!buf) return agent_err(c->out, "GET_WIDGET_TREE", "out of memory");
        StrBuf tb = sb_from_buf(buf, NOTE_AGENT_TREE_CAP);
        agent_build_widget_tree(c->app, tab, &tb);
        (void)agent_emit_str_data(c->out, str_make(tb.buf, tb.len));
        sb_cstr(c->out, "OK GET_WIDGET_TREE\n");
        return 1;
    }
    if (agent_is(cmd, "GET_MOUSE")) {
        sb_fmt(c->out, "mouse_x=%d\nmouse_y=%d\nin_window=%d\nOK GET_MOUSE\n",
               c->app->last_mouse_x, c->app->last_mouse_y, c->app->last_mouse_in ? 1 : 0);
        return 1;
    }
    if (agent_is(cmd, "GET_IDLE")) {
        i64 idle = agent_idle_ms(c->app, c->now);
        i64 edit_idle = agent_edit_idle_ms(c->app, c->now);
        b32 typing = (edit_idle >= 0 && edit_idle < (i64)NOTE_AGENT_TYPING_MS) ? 1 : 0;
        sb_fmt(c->out, "idle_ms=%lld\nedit_idle_ms=%lld\nfocused=%d\ntyping=%d\nOK GET_IDLE\n",
               (i64)idle, (i64)edit_idle, c->app->prev_focused_state ? 1 : 0, typing ? 1 : 0);
        return 1;
    }
    if (agent_is(cmd, "GET_CURSOR")) {
        if (!tab) return agent_err(c->out, "GET_CURSOR", "no active tab");
        const NoteDoc *cdoc = note_html_wy_active_doc(tab);
        i64 cur = cdoc->cursor;
        i64 slo = cur;
        i64 shi = cur;
        b32 has_sel = doc_sel_range(cdoc, &slo, &shi);
        sb_fmt(c->out, "cursor=%lld\nline=%lld\ncol=%lld\nsel_lo=%lld\nsel_hi=%lld\nhas_sel=%d\nOK GET_CURSOR\n",
               (i64)cur, (i64)(doc_line_from_offset(cdoc, cur) + 1),
               (i64)(doc_col_from_offset(cdoc, cur) + 1),
               (i64)slo, (i64)shi, has_sel ? 1 : 0);
        return 1;
    }
    if (agent_is(cmd, "GET_LINE")) {
        if (!tab) return agent_err(c->out, "GET_LINE", "no active tab");
        i64 line = doc_line_from_offset(&tab->doc, tab->doc.cursor) + 1;
        if (c->argc >= 2 && !str_parse_i64(c->argv[1], &line)) {
            return agent_err(c->out, "GET_LINE", "invalid line");
        }
        i64 ls = 0;
        i64 le = 0;
        i64 li = agent_line_bounds_1based(&tab->doc, line, &ls, &le);
        (void)agent_emit_data(c->out, &tab->doc, ls, i64_min(le - ls, (i64)NOTE_AGENT_READ_BYTES_MAX));
        sb_fmt(c->out, "OK GET_LINE line=%lld\n", (i64)(li + 1));
        return 1;
    }
    if (agent_is(cmd, "GET_VISIBLE")) {
        if (!tab) return agent_err(c->out, "GET_VISIBLE", "no active tab");
        i64 total = doc_total_lines(&tab->doc);
        i64 max_li = (total > 0) ? (total - 1) : 0;
        b32 is_active = (!c->tab_scoped || c->target_tab == c->app->active_tab) ? 1 : 0;
        b32 has_vis = is_active &&
                      (c->app->last_win_h > 0 || c->app->last_vis_start_line > 0 ||
                       c->app->last_vis_end_line > 0) &&
                      (c->app->last_vis_end_line >= c->app->last_vis_start_line);
        i64 start_li = has_vis ? i64_clamp(0, c->app->last_vis_start_line, max_li)
                               : i64_clamp(0, tab->top_line, max_li);
        i64 end_li = has_vis ? i64_clamp(start_li, c->app->last_vis_end_line, max_li)
                             : i64_min(max_li, start_li + NOTE_AGENT_VIS_FALLBACK);
        i64 off = doc_offset_from_line(&tab->doc, start_li);
        i64 lnext = 0;
        doc_line_bounds(&tab->doc, end_li, 0, 0, &lnext);
        const NoteTabV3Ext *tv3 = note_tab_v3_get(tab);
        if (!tv3 || !tv3->fold.any_collapsed) {
            i64 len = (lnext > off) ? (lnext - off) : 0;
            sb_fmt(c->out, "top_line=%lld\nend_line=%lld\nscroll_x=%d\n",
                   (i64)(start_li + 1), (i64)(end_li + 1), tab->scroll_x);
            (void)agent_emit_data(c->out, &tab->doc, off, i64_min(len, (i64)NOTE_AGENT_READ_MAX));
        } else {
            if (!has_vis) {
                i64 vis_cnt = 0;
                for (i64 ln = start_li; ln <= max_li; ++ln) {
                    if (note_fold_line_is_hidden(tab, ln)) continue;
                    end_li = ln;
                    if (++vis_cnt > (i64)NOTE_AGENT_VIS_FALLBACK) break;
                }
                doc_line_bounds(&tab->doc, end_li, 0, 0, &lnext);
            }
            i64 vcap = i64_clamp(1, (lnext > off ? lnext - off : 0) + 1, (i64)NOTE_AGENT_READ_MAX);
            char *vbuf = (char *)os_mem_alloc((usize)vcap);
            if (!vbuf) return agent_err(c->out, "GET_VISIBLE", "out of memory");
            StrBuf vb = sb_from_buf(vbuf, (isize)vcap);
            for (i64 ln = start_li; ln <= end_li; ++ln) {
                if (note_fold_line_is_hidden(tab, ln)) continue;
                i64 ls = 0;
                i64 ln_end = 0;
                doc_line_bounds(&tab->doc, ln, &ls, 0, &ln_end);
                i64 take = i64_min((ln_end > ls) ? (ln_end - ls) : 0, (i64)(vb.cap - 1 - vb.len));
                if (take <= 0) continue;
                i64 got = doc_read_bytes(&tab->doc, ls, (u8 *)(vb.buf + vb.len), take);
                if (got > 0) vb.len += (isize)got;
            }
            vb.buf[vb.len] = 0;
            sb_fmt(c->out, "top_line=%lld\nend_line=%lld\nscroll_x=%d\n",
                   (i64)(start_li + 1), (i64)(end_li + 1), tab->scroll_x);
            (void)agent_emit_str_data(c->out, str_make(vb.buf, vb.len));
            os_mem_free(vbuf);
        }
        sb_cstr(c->out, "OK GET_VISIBLE\n");
        return 1;
    }
    if (agent_is(cmd, "GET_SCROLL")) {
        if (!tab) return agent_err(c->out, "GET_SCROLL", "no active tab");
        sb_fmt(c->out, "top_line=%lld\ntop_subrow=%d\nscroll_px_off=%.2f\nscroll_x=%d\nOK GET_SCROLL\n",
               (i64)tab->top_line, tab->top_subrow, (f64)tab->scroll_px_off, tab->scroll_x);
        return 1;
    }
    if (agent_is(cmd, "GET_OVERLAYS")) {
        i32 emitted = 0;
        for (i32 i = 0; i < c->app->overlay_count; ++i) {
            const NoteOverlay *o = &c->app->overlays[i];
            if (c->tab_scoped && !agent_ovl_matches_tab(c->app, o, c->target_tab)) continue;
            sb_fmt(c->out, "OVERLAY %d active=%d tab=%d line=%lld col=%d..%d kind=%s",
                   i, (i == overlay_h_to_idx0(c->app->overlay_cur)) ? 1 : 0, tab_h_to_idx0(o->tab),
                   (i64)(o->line + 1), o->col_start, o->col_end, agent_ovl_kind_name(o->kind));
            agent_sb_qkv(c->out, " label=", o->label);
            if (o->author[0]) agent_sb_qkv(c->out, " author=", o->author);
            sb_char(c->out, '\n');
            emitted++;
        }
        sb_fmt(c->out, "OK GET_OVERLAYS count=%d cur=%d\n", emitted, overlay_h_to_idx0(c->app->overlay_cur));
        return 1;
    }
    return NOTE_AGENT_UNHANDLED;
}

static i32 agent_tab_opt_start(Str cmd) {
    const AgentCmdSpec *sp = agent_find_cmd_spec(cmd);
    return (sp && sp->tab_opt_at > 0) ? (i32)sp->tab_opt_at : 1;
}

static void agent_rewrite_cmd_alias(Str *argv, i32 *io_argc) {
    static const struct { const char *alias; const char *canon; } kAliases[] = {
        { "Toggle Word Mode", "Word Processing Mode" },
        { "Word Mode", "Word Processing Mode" },
        { "Toggle Minimap", "Minimap" },
        { "Toggle Log Table View", "Toggle Markdown WYSIWYG" },
        { "Toggle Table View", "Toggle Markdown WYSIWYG" },
        { "Toggle Table Grid", "Toggle Markdown WYSIWYG" },
    };
    i32 argc = *io_argc;
    if (argc < 2 || !agent_is(argv[0], "CMD")) return;
    char joined[NOTE_AGENT_CMD_JOIN_CAP];
    StrBuf jsb = sb_from_buf(joined, (isize)sizeof(joined));
    for (i32 i = 1; i < argc; ++i) {
        if (i > 1) sb_char(&jsb, ' ');
        sb_str(&jsb, argv[i]);
    }
    Str q = str_trim(str_make(jsb.buf, jsb.len));
    for (isize i = 0; i < countof(kAliases); ++i) {
        if (agent_is(q, kAliases[i].alias)) {
            argv[1] = str_from_cstr(kAliases[i].canon);
            *io_argc = 2;
            return;
        }
    }
}

static b32 agent_extract_tab_scope(const NoteApp *app, Str **io_argv, i32 *io_argc,
                                   i32 *out_tab, b32 *out_scoped, StrBuf *out) {
    *out_tab = app->active_tab;
    *out_scoped = 0;
    Str *argv = *io_argv;
    i32 argc = *io_argc;
    if (argc > 0 && agent_is(argv[0], "WITH_TAB")) {
        i64 tidx = 0;
        if (argc < NOTE_AGENT_ARG_THREE) return agent_err(out, "WITH_TAB", "missing tab index or command");
        if (!str_parse_i64(argv[1], &tidx) || tidx < 0 || tidx >= (i64)app->tab_count) {
            return agent_err(out, "WITH_TAB", "invalid tab index");
        }
        argv += 2;
        argc -= 2;
        *out_tab = (i32)tidx;
        *out_scoped = 1;
    }
    if (argc > 1) {
        i32 start = agent_tab_opt_start(argv[0]);
        for (i32 i = start; i < argc; ++i) {
            Cut kv = str_cut(argv[i], '=');
            if (!kv.ok || !agent_is(kv.head, "tab")) continue;
            i64 tidx = 0;
            if (!str_parse_i64(kv.tail, &tidx) || tidx < 0 || tidx >= (i64)app->tab_count) {
                sb_fmt(out, "ERR %.*s invalid tab index\n", (i32)argv[0].len, argv[0].cdata);
                return 0;
            }
            *out_tab = (i32)tidx;
            *out_scoped = 1;
            for (i32 j = i; j + 1 < argc; ++j) argv[j] = argv[j + 1];
            argc--;
            i--;
        }
    }
    agent_rewrite_cmd_alias(argv, &argc);
    *io_argv = argv;
    *io_argc = argc;
    return 1;
}

static i32 agent_cmd_put_ext(AgentCtx *c, NoteTab *tab) {
    Str cmd = c->argv[0];
    if (agent_is(cmd, "SELECT_LINES")) {
        i64 args[2];
        if (!tab || !agent_parse_i64_n(c, 1, 2, args)) return agent_err(c->out, "SELECT_LINES", "invalid range");
        i64 max_ln = i64_max(1, doc_total_lines(&tab->doc));
        i64 sline = i64_clamp(1, args[0], max_ln);
        i64 eline = i64_clamp(1, args[1], max_ln);
        if (sline > eline) {
            i64 tmp = sline;
            sline = eline;
            eline = tmp;
        }
        i64 lo = 0;
        i64 hi = 0;
        doc_line_bounds(&tab->doc, sline - 1, &lo, 0, 0);
        doc_line_bounds(&tab->doc, eline - 1, 0, &hi, 0);
        agent_set_sel(c->app, tab, lo, hi);
        sb_fmt(c->out, "OK SELECT_LINES start=%lld end=%lld lo=%lld hi=%lld\n",
               (i64)sline, (i64)eline, (i64)lo, (i64)hi);
        return 1;
    }
    if (agent_is(cmd, "SELECT_POS")) {
        i64 args[NOTE_AGENT_ARG_FOUR];
        if (!tab || !agent_parse_i64_n(c, 1, NOTE_AGENT_ARG_FOUR, args)) {
            return agent_err(c->out, "SELECT_POS", "invalid arguments");
        }
        i64 off0 = agent_resolve_line_col(&tab->doc, args[0], args[1], 0);
        i64 off1 = agent_resolve_line_col(&tab->doc, args[2], args[NOTE_AGENT_ARG_THREE], 0);
        agent_set_sel(c->app, tab, off0, off1);
        sb_fmt(c->out, "OK SELECT_POS lo=%lld hi=%lld\n",
               (i64)i64_min(off0, off1), (i64)i64_max(off0, off1));
        return 1;
    }
    if (agent_is(cmd, "PUT_CURSOR")) {
        i64 off = 0;
        if (!tab || c->argc < 2 || !str_parse_i64(c->argv[1], &off)) {
            return agent_err(c->out, "PUT_CURSOR", "invalid offset");
        }
        doc_move_cursor(&tab->doc, off, 0);
        note_app_ensure_cursor_visible(c->app, tab);
        agent_mark_dirty(c->app);
        sb_fmt(c->out, "OK PUT_CURSOR cursor=%lld\n", (i64)tab->doc.cursor);
        return 1;
    }
    if (agent_is(cmd, "PUT_BYTES")) {
        i64 args[2];
        if (!tab || c->argc < NOTE_AGENT_ARG_FOUR || !agent_parse_i64_n(c, 1, 2, args)) {
            return agent_err(c->out, "PUT_BYTES", "invalid arguments");
        }
        i64 lo = i64_clamp(0, args[0], tab->doc.total_bytes);
        i64 hi = i64_clamp(lo, lo + i64_max(0, args[1]), tab->doc.total_bytes);
        agent_set_sel(c->app, tab, lo, hi);
        agent_insert_and_mark(c, tab, c->argv[NOTE_AGENT_ARG_THREE]);
        sb_fmt(c->out, "OK PUT_BYTES off=%lld bytes=%lld\n", (i64)lo, (i64)c->argv[NOTE_AGENT_ARG_THREE].len);
        return 1;
    }
    if (agent_is(cmd, "PUT_LINE")) {
        i64 line = 1;
        if (!tab || c->argc < NOTE_AGENT_ARG_THREE || !str_parse_i64(c->argv[1], &line)) {
            return agent_err(c->out, "PUT_LINE", "invalid arguments");
        }
        i64 ls = 0;
        i64 le = 0;
        i64 li = agent_line_bounds_1based(&tab->doc, line, &ls, &le);
        agent_set_sel(c->app, tab, ls, le);
        agent_insert_and_mark(c, tab, c->argv[2]);
        sb_fmt(c->out, "OK PUT_LINE line=%lld bytes=%lld\n", (i64)(li + 1), (i64)tab->doc.total_bytes);
        return 1;
    }
    if (agent_is(cmd, "PUT_SELECTION")) {
        if (!tab || c->argc < 2) return agent_err(c->out, "PUT_SELECTION", "missing text");
        agent_insert_and_mark(c, tab, c->argv[1]);
        sb_fmt(c->out, "OK PUT_SELECTION bytes=%lld cursor=%lld\n",
               (i64)tab->doc.total_bytes, (i64)tab->doc.cursor);
        return 1;
    }
    if (agent_is(cmd, "PUT_SCROLL")) {
        i64 line = 1;
        if (!tab || c->argc < 2 || !str_parse_i64(c->argv[1], &line)) {
            return agent_err(c->out, "PUT_SCROLL", "invalid line");
        }
        i64 sx = (i64)tab->scroll_x;
        b32 has_sx = 0;
        if (c->argc >= NOTE_AGENT_ARG_THREE) {
            if (!str_parse_i64(c->argv[2], &sx)) return agent_err(c->out, "PUT_SCROLL", "invalid scroll_x");
            has_sx = 1;
        }
        i64 total = doc_total_lines(&tab->doc);
        i64 max_li = (total > 0) ? (total - 1) : 0;
        tab->top_line = i64_clamp(0, line - 1, max_li);
        tab->top_subrow = 0;
        tab->scroll_px_off = 0.0f;
        tab->scroll_rem_px = 0.0f;
        tab->scroll_vel_px = 0.0f;
        if (has_sx) tab->scroll_x = i32_max(0, (i32)sx);
        agent_mark_dirty(c->app);
        sb_fmt(c->out, "OK PUT_SCROLL top_line=%lld scroll_x=%d\n", (i64)tab->top_line, tab->scroll_x);
        return 1;
    }
    if (agent_is(cmd, "PUT_TAB_ORDER")) {
        i64 args[2];
        if (!agent_parse_i64_n(c, 1, 2, args) || args[0] < 0 || args[1] < 0 ||
            args[0] >= (i64)c->app->tab_count || args[1] >= (i64)c->app->tab_count) {
            return agent_err(c->out, "PUT_TAB_ORDER", "invalid tab indices");
        }
        note_app_reorder_tab(c->app, (i32)args[0], (i32)args[1]);
        agent_mark_dirty(c->app);
        sb_fmt(c->out, "OK PUT_TAB_ORDER from=%d to=%d active=%d\n",
               (i32)args[0], (i32)args[1], c->app->active_tab);
        return 1;
    }
    return NOTE_AGENT_UNHANDLED;
}

static void agent_ovl_clear_tab(NoteApp *app, i32 target_tab) {
    if (!app || !app->overlays || app->overlay_count <= 0) return;
    i32 dst = 0;
    OverlayH new_cur = overlay_h_nil();
    i32 old_cur = overlay_h_to_idx0(app->overlay_cur);
    for (i32 i = 0; i < app->overlay_count; ++i) {
        if (agent_ovl_matches_tab(app, &app->overlays[i], target_tab)) continue;
        if (i == old_cur) new_cur = overlay_h_from_idx0(dst);
        if (dst != i) app->overlays[dst] = app->overlays[i];
        dst++;
    }
    app->overlay_count = dst;
    app->overlay_cur = new_cur;
    agent_mark_dirty(app);
}

static b32 agent_ovl_parse_author(Str arg, Str *out_author) {
    Cut kv = str_cut(arg, '=');
    if (!kv.ok) return 0;
    if (agent_is(kv.head, "author") || agent_is(kv.head, "by") || agent_is(kv.head, "agent")) {
        *out_author = kv.tail;
        return 1;
    }
    return 0;
}

static void agent_ovl_parse_opts(const AgentCtx *c, i32 first, b32 *io_cs,
                                 NoteOverlayKind *out_kind, Str *out_lbl, Str *out_author) {
    static const AgentEnumMap kOvlKinds[] = {
        { "info", OVL_INFO }, { "warn", OVL_WARN }, { "warning", OVL_WARN },
        { "err", OVL_ERR }, { "error", OVL_ERR }, { "hint", OVL_HINT },
    };
    b32 got_kind = 0;
    *out_kind = OVL_INFO;
    *out_lbl = STR_EMPTY;
    *out_author = STR_EMPTY;
    for (i32 i = first; i < c->argc; ++i) {
        Cut kv = str_cut(c->argv[i], '=');
        b32 bv = 0;
        u32 ev = 0;
        if (agent_ovl_parse_author(c->argv[i], out_author)) {
            continue;
        }
        if (io_cs && kv.ok && agent_is(kv.head, "case") && agent_parse_bool(kv.tail, &bv)) {
            *io_cs = bv;
        } else if (!got_kind && (io_cs || out_lbl->len == 0) &&
                   agent_parse_enum(c->argv[i], kOvlKinds, countof(kOvlKinds),
                                    NOTE_AGENT_OVL_KINDS, &ev)) {
            *out_kind = (NoteOverlayKind)ev;
            got_kind = 1;
        } else if (out_lbl->len == 0) {
            *out_lbl = c->argv[i];
        }
    }
}

static i32 agent_cmd_overlays(AgentCtx *c, NoteTab *tab) {
    Str cmd = c->argv[0];
    b32 bg_tab = (c->tab_scoped && c->target_tab != c->app->active_tab) ? 1 : 0;
    if (agent_is(cmd, "OVERLAY_CLEAR")) {
        if (c->tab_scoped) agent_ovl_clear_tab(c->app, c->target_tab);
        else note_overlays_clear(c->app);
        agent_mark_dirty(c->app);
        sb_cstr(c->out, "OK OVERLAY_CLEAR\n");
        return 1;
    }
    if (agent_is(cmd, "OVERLAY_REMOVE")) {
        if (c->argc < 2 || c->argv[1].len <= 0) {
            return agent_err(c->out, "OVERLAY_REMOVE", "missing index or author");
        }
        Str author = STR_EMPTY;
        if (agent_ovl_parse_author(c->argv[1], &author)) {
            if (author.len <= 0) return agent_err(c->out, "OVERLAY_REMOVE", "empty author");
            i32 removed = note_overlays_remove_by_author(c->app, author);
            agent_mark_dirty(c->app);
            sb_fmt(c->out, "OK OVERLAY_REMOVE removed=%d count=%d\n", removed, c->app->overlay_count);
            return 1;
        }
        i64 idx = 0;
        if (!str_parse_i64(c->argv[1], &idx) || idx < 0 || idx >= (i64)c->app->overlay_count) {
            return agent_err(c->out, "OVERLAY_REMOVE", "invalid overlay index");
        }
        (void)note_overlays_remove(c->app, (i32)idx);
        agent_mark_dirty(c->app);
        sb_fmt(c->out, "OK OVERLAY_REMOVE count=%d\n", c->app->overlay_count);
        return 1;
    }
    if (agent_is(cmd, "OVERLAY_ADD") || agent_is(cmd, "ADD_OVERLAY")) {
        i64 line = 1;
        i64 c0 = 0;
        i64 c1 = 0;
        if (!tab || c->argc < 2 || !str_parse_i64(c->argv[1], &line)) {
            return agent_err(c->out, "OVERLAY_ADD", "invalid arguments");
        }
        i32 next_a = 2;
        if (c->argc >= NOTE_AGENT_ARG_FOUR &&
            str_parse_i64(c->argv[2], &c0) && str_parse_i64(c->argv[NOTE_AGENT_ARG_THREE], &c1)) {
            next_a = NOTE_AGENT_ARG_FOUR;
        } else {
            c0 = 0;
            c1 = 0;
        }
        if (!agent_ensure_overlays(c->app) || c->app->overlay_count >= NOTE_MAX_OVERLAYS) {
            return agent_err(c->out, "OVERLAY_ADD", "max overlays reached");
        }
        NoteOverlayKind kind = OVL_INFO;
        Str lbl = STR_EMPTY;
        Str author = STR_EMPTY;
        agent_ovl_parse_opts(c, next_a, 0, &kind, &lbl, &author);
        i64 total = doc_total_lines(&tab->doc);
        NoteOverlay *o = &c->app->overlays[c->app->overlay_count];
        mem_zero(o, sizeof(*o));
        o->tab = tab_h_from_idx0(c->target_tab);
        o->line = i64_clamp(0, line - 1, (total > 0) ? (total - 1) : 0);
        o->col_start = i32_max(0, (i32)c0);
        o->col_end = i32_max(o->col_start, (i32)c1);
        o->kind = kind;
        if (lbl.len > 0) cstr_copy(o->label, NOTE_OVL_LABEL_CAP, lbl);
        if (author.len > 0) cstr_copy(o->author, NOTE_OVL_AUTHOR_CAP, author);
        note_overlays_sync_offsets(c->app, o);
        i32 idx = c->app->overlay_count++;
        if (overlay_h_is_nil(c->app->overlay_cur) && !bg_tab) (void)note_overlays_goto(c->app, idx);
        agent_mark_dirty(c->app);
        sb_fmt(c->out, "OK OVERLAY_ADD idx=%d count=%d\n", idx, c->app->overlay_count);
        return 1;
    }
    if (agent_is(cmd, "OVERLAY_MARK_ALL")) {
        if (!tab || c->argc < 2 || c->argv[1].len <= 0) {
            return agent_err(c->out, "OVERLAY_MARK_ALL", "missing query");
        }
        b32 cs = 0;
        NoteOverlayKind kind = OVL_INFO;
        Str lbl = STR_EMPTY;
        Str author = STR_EMPTY;
        agent_ovl_parse_opts(c, 2, &cs, &kind, &lbl, &author);
        if (c->tab_scoped) agent_ovl_clear_tab(c->app, c->target_tab);
        else note_overlays_clear(c->app);
        if (!agent_ensure_overlays(c->app)) {
            return agent_err(c->out, "OVERLAY_MARK_ALL", "out of memory");
        }
        i32 base_idx = c->app->overlay_count;
        i64 pos = 0;
        i32 cnt = 0;
        i64 lo = 0;
        i64 hi = 0;
        while (base_idx + cnt < NOTE_MAX_OVERLAYS && pos <= tab->doc.total_bytes &&
               doc_find_next(&tab->doc, c->argv[1], pos, cs, 0, &lo, &hi) && lo >= pos) {
            i64 li = doc_line_from_offset(&tab->doc, lo);
            i64 ls = 0;
            i64 le = 0;
            doc_line_bounds(&tab->doc, li, &ls, &le, 0);
            NoteOverlay *o = &c->app->overlays[base_idx + cnt++];
            mem_zero(o, sizeof(*o));
            o->tab = tab_h_from_idx0(c->target_tab);
            o->line = li;
            o->col_start = (i32)i64_max(0, lo - ls);
            o->col_end = (i32)i64_max((i64)o->col_start, i64_min(hi, le) - ls);
            o->kind = kind;
            if (author.len > 0) cstr_copy(o->author, NOTE_OVL_AUTHOR_CAP, author);
            note_overlays_sync_offsets(c->app, o);
            pos = (hi > lo) ? hi : (lo + 1);
        }
        for (i32 i = 0; i < cnt; ++i) {
            NoteOverlay *o = &c->app->overlays[base_idx + i];
            if (lbl.len > 0) {
                (void)cstr_fmt(o->label, NOTE_OVL_LABEL_CAP, "%.*s (%d/%d)",
                               (i32)lbl.len, lbl.cdata, i + 1, cnt);
            } else {
                (void)cstr_fmt(o->label, NOTE_OVL_LABEL_CAP, "Match %d/%d", i + 1, cnt);
            }
        }
        c->app->overlay_count = base_idx + cnt;
        if (cnt > 0 && !bg_tab) (void)note_overlays_goto(c->app, base_idx);
        agent_mark_dirty(c->app);
        sb_fmt(c->out, "OK OVERLAY_MARK_ALL count=%d\n", cnt);
        return 1;
    }
    if (agent_is(cmd, "OVERLAY_NEXT") || agent_is(cmd, "OVERLAY_PREV")) {
        b32 is_next = agent_is(cmd, "OVERLAY_NEXT");
        const char *tag = is_next ? "OVERLAY_NEXT" : "OVERLAY_PREV";
        if (c->app->overlay_count <= 0) return agent_err(c->out, tag, "no overlays");
        (void)note_overlays_step(c->app, is_next ? 1 : -1);
        agent_mark_dirty(c->app);
        sb_fmt(c->out, "OK %s cur=%d count=%d\n", tag, overlay_h_to_idx0(c->app->overlay_cur), c->app->overlay_count);
        return 1;
    }
    if (agent_is(cmd, "OVERLAY_GOTO")) {
        i64 idx = 0;
        if (c->argc < 2 || !str_parse_i64(c->argv[1], &idx) ||
            idx < 0 || idx >= (i64)c->app->overlay_count) {
            return agent_err(c->out, "OVERLAY_GOTO", "invalid overlay index");
        }
        (void)note_overlays_goto(c->app, (i32)idx);
        agent_mark_dirty(c->app);
        sb_fmt(c->out, "OK OVERLAY_GOTO cur=%d count=%d\n", overlay_h_to_idx0(c->app->overlay_cur), c->app->overlay_count);
        return 1;
    }
    return NOTE_AGENT_UNHANDLED;
}

/* ---- Wave 12: Hybrid Plugin & Filetype Task Agent IPC Commands ---- */

static i32 agent_cmd_plugins(AgentCtx *c, NoteTab *tab) {
    (void)tab;
    Str cmd = c->argv[0];
    if (agent_is(cmd, "GET_PLUGINS")) {
        note_plugins_format_list(c->app, c->out);
        sb_fmt(c->out, "OK GET_PLUGINS count=%d\n", note_plugins_count(c->app));
        return 1;
    }
    if (agent_is(cmd, "GET_PLUGIN_ERRORS")) {
        note_plugins_format_errors(c->app, c->out);
        sb_fmt(c->out, "OK GET_PLUGIN_ERRORS count=%d\n", note_plugins_error_count(c->app));
        return 1;
    }
    if (agent_is(cmd, "PLUGIN_CALL")) {
        if (c->argc < NOTE_AGENT_ARG_THREE || c->argv[1].len <= 0 || c->argv[2].len <= 0)
            return agent_err(c->out, "PLUGIN_CALL", "missing plugin name or op");
        Str payload = (c->argc >= NOTE_AGENT_ARG_FOUR) ? c->argv[NOTE_AGENT_ARG_THREE] : STR_EMPTY;
        Str reply = STR_EMPTY;
        char *err = arena_push(c->a, char, ERR_CAP);
        if (!note_plugins_call(c->app, c->argv[1], c->argv[2], payload, c->a, &reply, err, ERR_CAP))
            return agent_err(c->out, "PLUGIN_CALL", err[0] ? err : "plugin call failed");
        (void)agent_emit_str_data(c->out, reply);
        sb_fmt(c->out, "OK PLUGIN_CALL bytes=%lld\n", (i64)reply.len);
        return 1;
    }
    if (agent_is(cmd, "PLUGIN_RELOAD")) {
        if (c->argc < 2 || c->argv[1].len <= 0) return agent_err(c->out, "PLUGIN_RELOAD", "missing plugin name");
        if (agent_is(c->argv[1], "all") || str_eq(c->argv[1], STR("*"))) {
            (void)note_plugins_poll_reload(c->app, c->now);
            sb_fmt(c->out, "OK PLUGIN_RELOAD count=%d\n", note_plugins_count(c->app));
            return 1;
        }
        if (!note_plugins_reload_one(c->app, c->argv[1]))
            return agent_err(c->out, "PLUGIN_RELOAD", "plugin not found or reload failed");
        sb_fmt(c->out, "OK PLUGIN_RELOAD name=%.*s\n", (i32)c->argv[1].len, c->argv[1].cdata);
        return 1;
    }
    if (agent_is(cmd, "PLUGIN_ENABLE")) {
        b32 en = 0;
        if (c->argc < NOTE_AGENT_ARG_THREE || c->argv[1].len <= 0 || !agent_parse_bool(c->argv[2], &en))
            return agent_err(c->out, "PLUGIN_ENABLE", "expected PLUGIN_ENABLE <name> <0|1>");
        if (!note_plugins_set_enabled(c->app, c->argv[1], en))
            return agent_err(c->out, "PLUGIN_ENABLE", "plugin not found");
        sb_fmt(c->out, "OK PLUGIN_ENABLE name=%.*s enabled=%d\n", (i32)c->argv[1].len, c->argv[1].cdata, en ? 1 : 0);
        return 1;
    }
    if (agent_is(cmd, "PLUGIN_UNQUARANTINE")) {
        if (c->argc < 2 || c->argv[1].len <= 0) return agent_err(c->out, "PLUGIN_UNQUARANTINE", "missing plugin name");
        if (!note_plugins_unquarantine(c->app, c->argv[1]))
            return agent_err(c->out, "PLUGIN_UNQUARANTINE", "plugin not found");
        sb_fmt(c->out, "OK PLUGIN_UNQUARANTINE name=%.*s\n", (i32)c->argv[1].len, c->argv[1].cdata);
        return 1;
    }
    if (agent_is(cmd, "PLUGIN_CLEAR_ERRORS")) {
        note_plugins_clear_errors(c->app);
        sb_cstr(c->out, "OK PLUGIN_CLEAR_ERRORS\n");
        return 1;
    }
    if (agent_is(cmd, "RUN_TASK")) {
        b32 ok = (c->argc >= 2 && c->argv[1].len > 0)
                     ? note_tasks_run_cmd(c->app, c->argv[1], (c->argc >= NOTE_AGENT_ARG_THREE) ? c->argv[2] : STR_EMPTY, c->now)
                     : note_tasks_run_active(c->app, c->now);
        agent_mark_dirty(c->app);
        if (!ok) return agent_err(c->out, "RUN_TASK", c->app->status_msg[0] ? c->app->status_msg : "task failed");
        sb_fmt(c->out, "OK RUN_TASK overlays=%d", c->app->overlay_count);
        agent_sb_qkv(c->out, " status=", c->app->status_msg);
        sb_char(c->out, '\n');
        return 1;
    }
    return NOTE_AGENT_UNHANDLED;
}

static const AgentCmdSpec kAgentPluginCmds[] = {
    { "GET_PLUGINS", 0, "plugins", 1, agent_cmd_plugins, "GET_PLUGINS", "List discovered WASM, native, and auto-compiled C plugins with runtime state", "GET_PLUGINS", "PLUGIN lines + OK GET_PLUGINS count=<N>" },
    { "GET_PLUGIN_ERRORS", 0, "plugins", 1, agent_cmd_plugins, "GET_PLUGIN_ERRORS", "List structured plugin error log entries (compile, load, trap, crash, timeout)", "GET_PLUGIN_ERRORS", "ERROR lines + OK GET_PLUGIN_ERRORS count=<N>" },
    { "PLUGIN_CALL", 0, "plugins", NOTE_AGENT_ARG_FOUR, agent_cmd_plugins, "PLUGIN_CALL <name> <op> [payload]", "Invoke an enabled plugin operation with optional payload", "PLUGIN_CALL upper transform \"hello\"", "DATA_BEGIN..DATA_END + OK PLUGIN_CALL bytes=<N>" },
    { "PLUGIN_RELOAD", 0, "plugins", 2, agent_cmd_plugins, "PLUGIN_RELOAD <name|all>", "Reload one plugin (recompiling .c if changed) or rescan all plugins", "PLUGIN_RELOAD upper", "OK PLUGIN_RELOAD name=<name>" },
    { "PLUGIN_ENABLE", 0, "plugins", NOTE_AGENT_ARG_THREE, agent_cmd_plugins, "PLUGIN_ENABLE <name> <0|1>", "Enable or disable a discovered plugin", "PLUGIN_ENABLE upper 1", "OK PLUGIN_ENABLE name=<name> enabled=<0|1>" },
    { "PLUGIN_UNQUARANTINE", 0, "plugins", 2, agent_cmd_plugins, "PLUGIN_UNQUARANTINE <name>", "Clear quarantine and trap counter for a faulted plugin", "PLUGIN_UNQUARANTINE upper", "OK PLUGIN_UNQUARANTINE name=<name>" },
    { "PLUGIN_CLEAR_ERRORS", 0, "plugins", 1, agent_cmd_plugins, "PLUGIN_CLEAR_ERRORS", "Clear the 64-entry plugin diagnostics error log", "PLUGIN_CLEAR_ERRORS", "OK PLUGIN_CLEAR_ERRORS" },
    { "RUN_TASK", 0, "plugins", 2, agent_cmd_plugins, "RUN_TASK [cmd_override [err_fmt]]", "Run configured filetype task or custom command and attach compiler error overlays", "RUN_TASK \"cc -fsyntax-only {file}\"", "OK RUN_TASK overlays=<N> status=\"<msg>\"" },
};

static const AgentCmdSpec *agent_plugin_cmd_table(isize *out_count) {
    if (out_count) *out_count = countof(kAgentPluginCmds);
    return kAgentPluginCmds;
}

static const AgentCmdSpec *agent_find_plugin_cmd_spec(Str name) {
    for (isize i = 0; i < countof(kAgentPluginCmds); ++i) {
        if (agent_is(name, kAgentPluginCmds[i].name) ||
            (kAgentPluginCmds[i].alias && agent_is(name, kAgentPluginCmds[i].alias))) {
            return &kAgentPluginCmds[i];
        }
    }
    return 0;
}

static b32 agent_cmd_help_plugins(AgentCtx *c, Str topic) {
    if (agent_is(topic, "plugins") || agent_is(topic, "tasks")) {
        sb_cstr(c->out, "Category: plugins\n");
        for (isize i = 0; i < countof(kAgentPluginCmds); ++i) {
            sb_fmt(c->out, "  %-18s %s\n", kAgentPluginCmds[i].name, kAgentPluginCmds[i].syntax);
        }
        sb_cstr(c->out, "OK HELP topic=plugins\n");
        return 1;
    }
    const AgentCmdSpec *sp = agent_find_plugin_cmd_spec(topic);
    if (sp) {
        sb_fmt(c->out, "Command: %s [%s]\n  Syntax:  %s\n  Desc:    %s\n  Example: %s\n  Returns: %s\nOK HELP topic=%s\n",
               sp->name, sp->cat, sp->syntax, sp->desc, sp->example, sp->ret, sp->name);
        return 1;
    }
    return 0;
}
