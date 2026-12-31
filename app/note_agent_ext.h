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

static const char *agent_focus_name(NoteFocusKind fk) {
    switch (fk) {
        case FOCUS_EDITOR:      return "editor";
        case FOCUS_FIND:        return "find";
        case FOCUS_REPLACE:     return "replace";
        case FOCUS_GOTO:        return "goto";
        case FOCUS_FONT_SEARCH: return "font_search";
        case FOCUS_UPDATER_URL: return "updater_url";
        case FOCUS_PALETTE:     return "palette";
        default:                return "unknown";
    }
}

static const char *agent_popover_name(NotePopoverKind pk) {
    switch (pk) {
        case POP_NONE:          return "none";
        case POP_SETTINGS:      return "settings";
        case POP_TOOLS:         return "tools";
        case POP_RECENT:        return "recent";
        case POP_LANG:          return "lang";
        case POP_EOL:           return "eol";
        case POP_UPDATER:       return "updater";
        case POP_CONFIRM_CLOSE: return "confirm_close";
        case POP_CONTEXT:       return "context";
        case POP_INDENT:        return "indent";
        case POP_HELP:          return "help";
        case POP_PALETTE:       return "palette";
        case POP_COMPARE:       return "compare";
        default:                return "unknown";
    }
}

static const char *agent_ovl_kind_name(NoteOverlayKind k) {
    switch (k) {
        case OVL_INFO: return "info";
        case OVL_WARN: return "warn";
        case OVL_ERR:  return "err";
        case OVL_HINT: return "hint";
        default:       return "info";
    }
}

static b32 agent_ensure_overlays(NoteApp *app) {
    if (!app) return 0;
    if (!app->overlays && app->perm.cur) {
        app->overlays = arena_push(&app->perm, NoteOverlay, NOTE_MAX_OVERLAYS);
        app->overlay_count = 0;
        app->overlay_cur = IDX_NONE;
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

static void agent_build_widget_tree(const NoteApp *app, const NoteTab *tab, StrBuf *tb) {
    const ChromeAnchors *ca = &app->anchors;
    i32 ww = (app->last_win_w > 0) ? app->last_win_w : app->saved_win.w;
    i32 wh = (app->last_win_h > 0) ? app->last_win_h : app->saved_win.h;

    sb_fmt(tb, "WINDOW w=%d h=%d dpi=%.2f zoom=%.2f focus=%s popover=%s distraction_free=%d\n",
           ww, wh, (f64)app->dpi_scale, (f64)app->zoom,
           agent_focus_name(app->focus), agent_popover_name(app->popover),
           app->distraction_free ? 1 : 0);

    sb_fmt(tb, "  TAB_BAR rect=(0,0,%d,%d) count=%d active=%d\n",
           ww, ca->tabs_h, app->tab_count, app->active_tab);
    for (i32 i = 0; i < app->tab_count; ++i) {
        const NoteTab *t = &app->tabs[i];
        Rect tr = ca->tab_rects[i];
        Str lang = syn_lang_label(t->lang);
        sb_fmt(tb, "    TAB[%d] rect=(%d,%d,%d,%d) active=%d scratch=%d dirty=%d lang=%.*s(%s)",
               i, tr.x, tr.y, tr.w, tr.h, (i == app->active_tab) ? 1 : 0,
               t->is_scratch ? 1 : 0, t->doc.dirty ? 1 : 0,
               (i32)lang.len, lang.cdata, t->lang_manual ? "manual" : "auto");
        agent_sb_qkv(tb, " title=", t->display_title);
        agent_sb_qkv(tb, " path=", t->path);
        sb_char(tb, '\n');
    }

    sb_fmt(tb, "  TOOLBAR rect=(0,%d,%d,%d)\n", ca->tabs_h, ww, ca->tool_h);
    agent_tree_rect(tb, "    ", "settings_btn", ca->settings_btn);
    agent_tree_rect(tb, "    ", "tools_btn", ca->tools_btn);
    agent_tree_rect(tb, "    ", "recent_btn", ca->recent_btn);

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
    sb_fmt(tb, "  EDITOR rect=(%d,%d,%d,%d) vis_lines=%lld..%lld top_line=%lld scroll_x=%d\n",
           ca->editor_rect.x, ca->editor_rect.y, ca->editor_rect.w, ca->editor_rect.h,
           (i64)(vis_s + 1), (i64)(vis_e + 1),
           (i64)(tab ? tab->top_line : 0), tab ? tab->scroll_x : 0);

    i32 sy = i32_max(0, wh - ca->status_h);
    sb_fmt(tb, "  STATUS_BAR rect=(0,%d,%d,%d)\n", sy, ww, ca->status_h);
    agent_tree_rect(tb, "    ", "lang_btn", ca->lang_btn);
    agent_tree_rect(tb, "    ", "eol_btn", ca->eol_btn);
    agent_tree_rect(tb, "    ", "indent_btn", ca->indent_btn);
    agent_tree_rect(tb, "    ", "updater_btn", ca->updater_btn);
    if (app->overlay_count > 0) {
        agent_tree_rect(tb, "    ", "overlay_prev_btn", ca->overlay_prev_btn);
        agent_tree_rect(tb, "    ", "overlay_next_btn", ca->overlay_next_btn);
        agent_tree_rect(tb, "    ", "overlay_clear_btn", ca->overlay_clear_btn);
    }

    sb_fmt(tb, "  OVERLAYS count=%d cur=%d\n", app->overlay_count, app->overlay_cur);
}

static i32 agent_cmd_get_ext(AgentCtx *c, NoteTab *tab) {
    Str cmd = c->argv[0];
    if (agent_is(cmd, "GET_FRAME")) {
        if (c->argc < 2 || c->argv[1].len <= 0) return agent_err(c->out, "GET_FRAME", "missing path");
        const char *path = str_to_cstr(c->a, c->argv[1]);
        Rect crop = {0};
        const Rect *crop_ptr = 0;
        const u32 *src_px = c->live_px;
        i32 src_w = c->live_w;
        i32 src_h = c->live_h;
        u32 *tmp_px = 0;
        if (c->argc == NOTE_AGENT_ARG_THREE) {
            if ((!src_px || src_w <= 0 || src_h <= 0) && c->app->anchors.editor_rect.w <= 0) {
                i32 rw = (c->app->saved_win.w >= NOTE_AGENT_CAP_MIN_W)
                             ? c->app->saved_win.w : NOTE_AGENT_CAP_DEF_W;
                i32 rh = (c->app->saved_win.h >= NOTE_AGENT_CAP_MIN_H)
                             ? c->app->saved_win.h : NOTE_AGENT_CAP_DEF_H;
                rw = i32_clamp(NOTE_AGENT_CAP_MIN_W, rw, NOTE_AGENT_CAP_MAX_DIM);
                rh = i32_clamp(NOTE_AGENT_CAP_MIN_H, rh, NOTE_AGENT_CAP_MAX_DIM);
                tmp_px = (u32 *)os_mem_calloc((usize)rw * (usize)rh, sizeof(u32));
                if (tmp_px) {
                    SwCanvas cv;
                    canvas_init(&cv, tmp_px, rw, rh);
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
                    (void)note_app_update_and_render(c->app, ri, &cv, c->now);
                    c->app->skip_bg_in_render = prev_skip;
                    src_px = tmp_px;
                    src_w = rw;
                    src_h = rh;
                }
            }
            Str reg = c->argv[2];
            if (agent_is(reg, "editor")) crop = c->app->anchors.editor_rect;
            else if (agent_is(reg, "toolbar")) crop = c->app->anchors.toolbar_rect;
            else if (agent_is(reg, "status")) crop = c->app->anchors.status_rect;
            else if (agent_is(reg, "tabs")) crop = c->app->anchors.tabs_rect;
            else {
                if (tmp_px) os_mem_free(tmp_px);
                return agent_err(c->out, "GET_FRAME", "unknown region");
            }
            crop_ptr = &crop;
        } else if (c->argc == NOTE_AGENT_ARG_SIX) {
            i64 cx = 0;
            i64 cy = 0;
            i64 cw = 0;
            i64 ch = 0;
            if (!str_parse_i64(c->argv[2], &cx) || !str_parse_i64(c->argv[NOTE_AGENT_ARG_THREE], &cy) ||
                !str_parse_i64(c->argv[NOTE_AGENT_ARG_FOUR], &cw) ||
                !str_parse_i64(c->argv[NOTE_AGENT_ARG_FOUR + 1], &ch) || cw <= 0 || ch <= 0) {
                return agent_err(c->out, "GET_FRAME", "invalid crop rect");
            }
            crop = rect_make((i32)cx, (i32)cy, (i32)cw, (i32)ch);
            crop_ptr = &crop;
        } else if (c->argc != 2) {
            return agent_err(c->out, "GET_FRAME", "invalid arguments");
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
        i64 cur = tab->doc.cursor;
        i64 slo = cur;
        i64 shi = cur;
        b32 has_sel = doc_sel_range(&tab->doc, &slo, &shi);
        sb_fmt(c->out, "cursor=%lld\nline=%lld\ncol=%lld\nsel_lo=%lld\nsel_hi=%lld\nhas_sel=%d\nOK GET_CURSOR\n",
               (i64)cur, (i64)(doc_line_from_offset(&tab->doc, cur) + 1),
               (i64)(doc_col_from_offset(&tab->doc, cur) + 1),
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
        i64 len = (lnext > off) ? (lnext - off) : 0;
        sb_fmt(c->out, "top_line=%lld\nend_line=%lld\nscroll_x=%d\n",
               (i64)(start_li + 1), (i64)(end_li + 1), tab->scroll_x);
        (void)agent_emit_data(c->out, &tab->doc, off, i64_min(len, (i64)NOTE_AGENT_READ_MAX));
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
            if (c->tab_scoped) {
                b32 match = (o->tab_idx == c->target_tab) ||
                            (o->tab_idx < 0 && c->target_tab == c->app->active_tab);
                if (!match) continue;
            }
            sb_fmt(c->out, "OVERLAY %d active=%d tab=%d line=%lld col=%d..%d kind=%s",
                   i, (i == c->app->overlay_cur) ? 1 : 0, o->tab_idx,
                   (i64)(o->line + 1), o->col_start, o->col_end, agent_ovl_kind_name(o->kind));
            agent_sb_qkv(c->out, " label=", o->label);
            if (o->author[0]) agent_sb_qkv(c->out, " author=", o->author);
            sb_char(c->out, '\n');
            emitted++;
        }
        sb_fmt(c->out, "OK GET_OVERLAYS count=%d cur=%d\n", emitted, c->app->overlay_cur);
        return 1;
    }
    return NOTE_AGENT_UNHANDLED;
}

static i32 agent_tab_opt_start(Str cmd) {
    if (agent_is(cmd, "SPAN")) return NOTE_AGENT_ARG_FIVE;
    if (agent_is(cmd, "PUT_BYTES") || agent_is(cmd, "SPAN_BYTES")) return NOTE_AGENT_ARG_FOUR;
    if (agent_is(cmd, "PUT_LINE") || agent_is(cmd, "REPLACE") || agent_is(cmd, "REPLACE_ALL") ||
        agent_is(cmd, "SET") || agent_is(cmd, "PUT_SETTING") || agent_is(cmd, "DIFF_OPEN")) return NOTE_AGENT_ARG_THREE;
    if (agent_is(cmd, "PUT_TEXT") || agent_is(cmd, "SET_TEXT") || agent_is(cmd, "INSERT") ||
        agent_is(cmd, "APPEND") || agent_is(cmd, "INPUT_TEXT") || agent_is(cmd, "PUT_SELECTION") ||
        agent_is(cmd, "FIND") || agent_is(cmd, "FIND_ALL") || agent_is(cmd, "OVERLAY_MARK_ALL") ||
        agent_is(cmd, "OPEN") || agent_is(cmd, "OPEN_NEW") || agent_is(cmd, "PUT_OPEN") ||
        agent_is(cmd, "PUT_OPEN_NEW") || agent_is(cmd, "SAVE_AS") || agent_is(cmd, "EMBED_IMAGE") ||
        agent_is(cmd, "GET_FRAME") || agent_is(cmd, "CMD")) return 2;
    return 1;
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
    *io_argv = argv;
    *io_argc = argc;
    return 1;
}

static i32 agent_cmd_put_ext(AgentCtx *c, NoteTab *tab) {
    Str cmd = c->argv[0];
    if (agent_is(cmd, "SELECT_LINES")) {
        i64 sline = 1;
        i64 eline = 1;
        if (!tab || c->argc < NOTE_AGENT_ARG_THREE ||
            !str_parse_i64(c->argv[1], &sline) || !str_parse_i64(c->argv[2], &eline)) {
            return agent_err(c->out, "SELECT_LINES", "invalid range");
        }
        i64 max_ln = i64_max(1, doc_total_lines(&tab->doc));
        sline = i64_clamp(1, sline, max_ln);
        eline = i64_clamp(1, eline, max_ln);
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
        i64 l0 = 1;
        i64 c0 = 1;
        i64 l1 = 1;
        i64 c1 = 1;
        if (!tab || c->argc < NOTE_AGENT_ARG_FIVE ||
            !str_parse_i64(c->argv[1], &l0) || !str_parse_i64(c->argv[2], &c0) ||
            !str_parse_i64(c->argv[NOTE_AGENT_ARG_THREE], &l1) ||
            !str_parse_i64(c->argv[NOTE_AGENT_ARG_FOUR], &c1)) {
            return agent_err(c->out, "SELECT_POS", "invalid arguments");
        }
        i64 off0 = agent_resolve_line_col(&tab->doc, l0, c0, 0);
        i64 off1 = agent_resolve_line_col(&tab->doc, l1, c1, 0);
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
        c->app->fast_paint.valid = 0;
        sb_fmt(c->out, "OK PUT_CURSOR cursor=%lld\n", (i64)tab->doc.cursor);
        return 1;
    }
    if (agent_is(cmd, "PUT_BYTES")) {
        i64 off = 0;
        i64 del_len = 0;
        if (!tab || c->argc < NOTE_AGENT_ARG_FOUR ||
            !str_parse_i64(c->argv[1], &off) || !str_parse_i64(c->argv[2], &del_len)) {
            return agent_err(c->out, "PUT_BYTES", "invalid arguments");
        }
        i64 lo = i64_clamp(0, off, tab->doc.total_bytes);
        i64 hi = i64_clamp(lo, lo + i64_max(0, del_len), tab->doc.total_bytes);
        agent_set_sel(c->app, tab, lo, hi);
        if (c->argv[NOTE_AGENT_ARG_THREE].len > 0 || tab->doc.has_sel) {
            (void)doc_insert_text(&tab->doc, c->argv[NOTE_AGENT_ARG_THREE], c->now, 0);
            agent_mark_edited(c->app, tab, c->now);
        }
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
        if (c->argv[2].len > 0 || tab->doc.has_sel) {
            (void)doc_insert_text(&tab->doc, c->argv[2], c->now, 0);
            agent_mark_edited(c->app, tab, c->now);
        }
        sb_fmt(c->out, "OK PUT_LINE line=%lld bytes=%lld\n", (i64)(li + 1), (i64)tab->doc.total_bytes);
        return 1;
    }
    if (agent_is(cmd, "PUT_SELECTION")) {
        if (!tab || c->argc < 2) return agent_err(c->out, "PUT_SELECTION", "missing text");
        if (c->argv[1].len > 0 || tab->doc.has_sel) {
            (void)doc_insert_text(&tab->doc, c->argv[1], c->now, 0);
            agent_mark_edited(c->app, tab, c->now);
        }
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
        c->app->fast_paint.valid = 0;
        sb_fmt(c->out, "OK PUT_SCROLL top_line=%lld scroll_x=%d\n", (i64)tab->top_line, tab->scroll_x);
        return 1;
    }
    if (agent_is(cmd, "PUT_TAB_ORDER")) {
        i64 from_i = 0;
        i64 to_i = 0;
        if (c->argc < NOTE_AGENT_ARG_THREE || !str_parse_i64(c->argv[1], &from_i) ||
            !str_parse_i64(c->argv[2], &to_i) || from_i < 0 || to_i < 0 ||
            from_i >= (i64)c->app->tab_count || to_i >= (i64)c->app->tab_count) {
            return agent_err(c->out, "PUT_TAB_ORDER", "invalid tab indices");
        }
        note_app_reorder_tab(c->app, (i32)from_i, (i32)to_i);
        c->app->fast_paint.valid = 0;
        sb_fmt(c->out, "OK PUT_TAB_ORDER from=%d to=%d active=%d\n",
               (i32)from_i, (i32)to_i, c->app->active_tab);
        return 1;
    }
    return NOTE_AGENT_UNHANDLED;
}

static void agent_ovl_clear_tab(NoteApp *app, i32 target_tab) {
    if (!app || !app->overlays || app->overlay_count <= 0) return;
    i32 dst = 0;
    i32 new_cur = IDX_NONE;
    for (i32 i = 0; i < app->overlay_count; ++i) {
        const NoteOverlay *o = &app->overlays[i];
        b32 match = (o->tab_idx == target_tab) ||
                    (o->tab_idx < 0 && target_tab == app->active_tab);
        if (match) continue;
        if (i == app->overlay_cur) new_cur = dst;
        if (dst != i) app->overlays[dst] = app->overlays[i];
        dst++;
    }
    app->overlay_count = dst;
    app->overlay_cur = new_cur;
    app->fast_paint.valid = 0;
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

static i32 agent_cmd_overlays(AgentCtx *c, NoteTab *tab) {
    static const AgentEnumMap kOvlKinds[] = {
        { "info", OVL_INFO }, { "warn", OVL_WARN }, { "warning", OVL_WARN },
        { "err", OVL_ERR }, { "error", OVL_ERR }, { "hint", OVL_HINT },
    };
    Str cmd = c->argv[0];
    b32 bg_tab = (c->tab_scoped && c->target_tab != c->app->active_tab) ? 1 : 0;
    if (agent_is(cmd, "OVERLAY_CLEAR")) {
        if (c->tab_scoped) agent_ovl_clear_tab(c->app, c->target_tab);
        else note_overlays_clear(c->app);
        c->app->fast_paint.valid = 0;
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
            sb_fmt(c->out, "OK OVERLAY_REMOVE removed=%d count=%d\n", removed, c->app->overlay_count);
            return 1;
        }
        i64 idx = 0;
        if (!str_parse_i64(c->argv[1], &idx) || idx < 0 || idx >= (i64)c->app->overlay_count) {
            return agent_err(c->out, "OVERLAY_REMOVE", "invalid overlay index");
        }
        (void)note_overlays_remove(c->app, (i32)idx);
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
        b32 got_kind = 0;
        Str lbl = STR_EMPTY;
        Str author = STR_EMPTY;
        for (i32 i = next_a; i < c->argc; ++i) {
            u32 kv = 0;
            if (agent_ovl_parse_author(c->argv[i], &author)) {
                continue;
            }
            if (!got_kind && lbl.len == 0 &&
                agent_parse_enum(c->argv[i], kOvlKinds, countof(kOvlKinds),
                                 NOTE_AGENT_OVL_KINDS, &kv)) {
                kind = (NoteOverlayKind)kv;
                got_kind = 1;
            } else if (lbl.len == 0) {
                lbl = c->argv[i];
            }
        }
        i64 total = doc_total_lines(&tab->doc);
        NoteOverlay *o = &c->app->overlays[c->app->overlay_count];
        mem_zero(o, sizeof(*o));
        o->tab_idx = c->target_tab;
        o->line = i64_clamp(0, line - 1, (total > 0) ? (total - 1) : 0);
        o->col_start = i32_max(0, (i32)c0);
        o->col_end = i32_max(o->col_start, (i32)c1);
        o->kind = kind;
        if (lbl.len > 0) cstr_copy(o->label, NOTE_OVL_LABEL_CAP, lbl);
        if (author.len > 0) cstr_copy(o->author, NOTE_OVL_AUTHOR_CAP, author);
        note_overlays_sync_offsets(c->app, o);
        i32 idx = c->app->overlay_count++;
        if (c->app->overlay_cur < 0 && !bg_tab) (void)note_overlays_goto(c->app, idx);
        c->app->fast_paint.valid = 0;
        sb_fmt(c->out, "OK OVERLAY_ADD idx=%d count=%d\n", idx, c->app->overlay_count);
        return 1;
    }
    if (agent_is(cmd, "OVERLAY_MARK_ALL")) {
        if (!tab || c->argc < 2 || c->argv[1].len <= 0) {
            return agent_err(c->out, "OVERLAY_MARK_ALL", "missing query");
        }
        b32 cs = 0;
        b32 got_kind = 0;
        NoteOverlayKind kind = OVL_INFO;
        Str lbl = STR_EMPTY;
        Str author = STR_EMPTY;
        for (i32 i = 2; i < c->argc; ++i) {
            Cut kv = str_cut(c->argv[i], '=');
            b32 bv = 0;
            u32 ev = 0;
            if (agent_ovl_parse_author(c->argv[i], &author)) {
                continue;
            } else if (kv.ok && agent_is(kv.head, "case") && agent_parse_bool(kv.tail, &bv)) {
                cs = bv;
            } else if (!got_kind && agent_parse_enum(c->argv[i], kOvlKinds, countof(kOvlKinds),
                                                     NOTE_AGENT_OVL_KINDS, &ev)) {
                kind = (NoteOverlayKind)ev;
                got_kind = 1;
            } else if (lbl.len == 0) {
                lbl = c->argv[i];
            }
        }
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
            o->tab_idx = c->target_tab;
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
        c->app->fast_paint.valid = 0;
        sb_fmt(c->out, "OK OVERLAY_MARK_ALL count=%d\n", cnt);
        return 1;
    }
    if (agent_is(cmd, "OVERLAY_NEXT") || agent_is(cmd, "OVERLAY_PREV")) {
        b32 is_next = agent_is(cmd, "OVERLAY_NEXT");
        const char *tag = is_next ? "OVERLAY_NEXT" : "OVERLAY_PREV";
        if (c->app->overlay_count <= 0) return agent_err(c->out, tag, "no overlays");
        (void)note_overlays_step(c->app, is_next ? 1 : -1);
        c->app->fast_paint.valid = 0;
        sb_fmt(c->out, "OK %s cur=%d count=%d\n", tag, c->app->overlay_cur, c->app->overlay_count);
        return 1;
    }
    if (agent_is(cmd, "OVERLAY_GOTO")) {
        i64 idx = 0;
        if (c->argc < 2 || !str_parse_i64(c->argv[1], &idx) ||
            idx < 0 || idx >= (i64)c->app->overlay_count) {
            return agent_err(c->out, "OVERLAY_GOTO", "invalid overlay index");
        }
        (void)note_overlays_goto(c->app, (i32)idx);
        c->app->fast_paint.valid = 0;
        sb_fmt(c->out, "OK OVERLAY_GOTO cur=%d count=%d\n", c->app->overlay_cur, c->app->overlay_count);
        return 1;
    }
    return NOTE_AGENT_UNHANDLED;
}

static i32 agent_cmd_ext(AgentCtx *c, NoteTab *tab) {
    i32 res = agent_cmd_get_ext(c, tab);
    if (res == NOTE_AGENT_UNHANDLED) res = agent_cmd_put_ext(c, tab);
    if (res == NOTE_AGENT_UNHANDLED) res = agent_cmd_overlays(c, tab);
    return res;
}

static inline Str note_agent_usage_text(void) {
    return STR(
        "NoteDesk — Pure C11 Native Notepad & Agent-Controllable Editor\n"
        "\n"
        "USAGE:\n"
        "  notedesk [options] [file ...]\n"
        "\n"
        "CLI FLAGS:\n"
        "  -h, --help, --usage        Print this CLI and Agent Protocol reference and exit\n"
        "  --ctl[=<endpoint>] [cmd]   Send IPC command(s) to live NoteDesk and exit (no GUI;\n"
        "                             optional --endpoint <path>; @- substitutes raw stdin)\n"
        "  --agent                    Headless stdin/stdout agent control loop (no GUI)\n"
        "  --agent-ipc[=<endpoint>]   Force-enable or override live IPC endpoint (enabled by default;\n"
        "                             toggle in Settings or config.ini agent_ipc = 0|1)\n"
        "  --no-agent-ipc             Disable the live IPC agent server for this session\n"
        "  --diff <fileA> <fileB>     Launch directly in side-by-side Diff / Compare mode\n"
        "  --bench-startup[=<path>]   Measure TTU startup timings and exit\n"
        "  --prof=<path>              Write Spall profiling trace\n"
        "\n"
        "AGENT PROTOCOL FRAMING:\n"
        "  - Commands are separated by ';' or newline ('\\n'). Use 'HELP [topic]' for details.\n"
        "  - Quoted strings \"...\" support escapes: \\n, \\r, \\t, \\\", \\\\ (';' and END are literal).\n"
        "  - Raw strings '...' ('' -> ') and r\"...\" disable backslash escaping (ideal for\n"
        "    Windows paths like 'C:\\Users\\me\\notes.md' or r\"C:\\dir\\file.txt\" without \\n/\\t).\n"
        "  - Arbitrary raw/binary input literals: @<bytes>\\n<exact raw bytes> (works in any arg,\n"
        "    zero escaping, binary/NUL/newline/quote/END safe, up to 16 MB; --ctl accepts @-).\n"
        "  - Target any tab without stealing focus: prefix 'WITH_TAB <idx> <cmd...>' or pass 'tab=<idx>'.\n"
        "  - Terminate each request batch with 'END'; every response ends with 'END\\n'.\n"
        "  - Lossless payload read-outs use: DATA_BEGIN <bytes>\\n<payload>\\nDATA_END\\n\n"
        "  - Status lines start with 'OK <CMD> ...' or 'ERR <CMD> <reason>'.\n"
        "\n"
        "FILES & TABS:\n"
        "  NEW | OPEN <path> | OPEN_NEW <path> | PUT_OPEN <path> | PUT_OPEN_NEW <path>\n"
        "  SAVE | SAVE_AS <path> | CLOSE [idx] | TAB <idx> | PUT_TAB <idx>\n"
        "  PUT_TAB_ORDER <from> <to> | TABS | GET_TABS | RECENT | WITH_TAB <idx> <cmd...>\n"
        "\n"
        "INSPECTION (GET_* & READ):\n"
        "  GET_STATE | GET_CURSOR | GET_LINE [line_1based] | GET_LINES <start> <end> [numbered=1]\n"
        "  GET_VISIBLE | GET_SCROLL | GET_SELECTION | GET_MOUSE | GET_IDLE | GET_WIDGET_TREE\n"
        "  GET_FRAME <png_path> [x y w h | editor | toolbar | status | tabs]\n"
        "  READ [start_line [end_line]] | READ_BYTES <off> <len>\n"
        "  FIND_ALL <query> [case=0|1] [max=N] | LIST_COMMANDS | HELP [category|command]\n"
        "\n"
        "NAVIGATION, EDITING, PATCH & DIFF:\n"
        "  CURSOR <off> | PUT_CURSOR <off> | GOTO <line> [col] | PUT_SCROLL <line> [scroll_x]\n"
        "  SELECT <lo> <hi> | SELECT_ALL | SELECT_LINE | SELECT_LINES <s1> <e1> | SELECT_POS <l0> <c0> <l1> <c1>\n"
        "  INSERT <text> | APPEND <text> | SET_TEXT <text> | PUT_TEXT <text>\n"
        "  PUT_LINE <line_1based> <text> | PUT_SELECTION <text> | PUT_BYTES <off> <del_len> <text>\n"
        "  DELETE <off> <len> | DELETE_SEL | UNDO | REDO | MARK | GET_DIFF [since_gen]\n"
        "  PATCH_BEGIN | SPAN <line> <col0> <col1> <payload> | SPAN_BYTES <o0> <o1> <payload> | PATCH_END\n"
        "  FIND <q> [case=0|1] [prev=0|1] | REPLACE <q> <r> [case=0|1] | REPLACE_ALL <q> <r> [case=0|1]\n"
        "  TOGGLE_CHECKBOX [line_1based] | EMBED_IMAGE <path>\n"
        "\n"
        "COMPARE / DIFF MODE:\n"
        "  DIFF_TABS <tabA> <tabB> | DIFF_OPEN <pathA> <pathB> | DIFF_SAVED | DIFF_CLIPBOARD\n"
        "  DIFF_NEXT | DIFF_PREV | DIFF_SET [unified=0|1] [ignore_ws=0|1] [changes_only=0|1]\n"
        "  DIFF_APPLY <hunk_idx> <ltr|rtl> | DIFF_CLOSE | GET_DIFF_VIEW\n"
        "\n"
        "SAVEPOINTS / CHECKPOINTS:\n"
        "  CHECKPOINT [tab|app] [name] | CHECKPOINT_APP [name] | RESTORE [name|id]\n"
        "  RESTORE_APP [name|id] | CHECKPOINTS | GET_CHECKPOINTS | CHECKPOINT_DROP <name|id|all>\n"
        "\n"
        "SYNTHETIC INPUT & LIVE OVERLAYS:\n"
        "  INPUT_CLICK <x> <y> [left|middle|right] | INPUT_MOVE <x> <y> | INPUT_SCROLL <dx> <dy>\n"
        "  INPUT_KEY <key> [mods] | INPUT_TEXT <payload>\n"
        "  OVERLAY_ADD <line_1based> [col0 col1] [info|warn|err|hint] [\"<label>\"] [author=<name>]\n"
        "  OVERLAY_MARK_ALL <query> [case=0|1] [info|warn|err|hint] [\"<label>\"] [author=<name>]\n"
        "  OVERLAY_REMOVE <idx | author=<name>> | OVERLAY_NEXT | OVERLAY_PREV | OVERLAY_GOTO <idx>\n"
        "  OVERLAY_CLEAR | GET_OVERLAYS\n"
        "\n"
        "SETTINGS & COMMANDS:\n"
        "  SET <key> <val> | PUT_SETTING <key> <val>\n"
        "    keys: theme, editor_font, code_font, font_size, word_wrap, line_numbers,\n"
        "          whitespace, syntax, auto_indent, use_spaces, tab_width, scroll_smooth,\n"
        "          wide_margin, md_wysiwyg, lang, restore_session, agent_ipc, zoom\n"
        "  CMD <id|label> | QUIT\n"
        "\n"
        "EXAMPLES:\n"
        "  notedesk --ctl \"GET_STATE\"\n"
        "  printf 'raw; text\\n' | notedesk --ctl \"PUT_TEXT @-\"\n"
        "  notedesk --ctl \"GET_FRAME /tmp/ed.png editor\"\n"
        "  printf 'OPEN notes.md; MARK; PUT_LINE 1 \"# New\"; GET_DIFF; END\\n' | notedesk --agent\n"
    );
}
