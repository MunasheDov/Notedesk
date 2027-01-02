#pragma once

/* app/note_ctx_ext.h — Context menu builders & actions (included by note_ctx_pop.h). */

/* ---- Context Menu Actions & Rendering (Unified Command Table) ---- */

typedef struct {
    const char *label;
    i32         kind;
    NoteCmdId   sc_cmd;
} NoteCtxTabExtra;

static b32 note_ctx_tab_has_real_path(const NoteTab *tab) {
    if (!tab) return 0;
    return (!tab->is_scratch && !tab->is_diff && !tab->is_virtual_doc && tab->path[0]) ? 1 : 0;
}

static Str note_ctx_tab_basename(const NoteTab *tab) {
    if (!tab) return STR_EMPTY;
    if (tab->path[0]) {
        const char *p = tab->path;
        const char *last = p;
        for (const char *s = p; *s; ++s) {
            if (*s == '/' || *s == '\\') last = s + 1;
        }
        if (last[0]) return str_from_cstr(last);
    }
    return tab->display_title[0] ? str_from_cstr(tab->display_title) : STR_EMPTY;
}

static b32 note_ctx_tab_is_pinned(const NoteTab *tab) {
    if (!tab || !tab->v3_ext) return 0;
    return ((const NoteTabV3Ext *)tab->v3_ext)->pinned ? 1 : 0;
}

static i32 note_ctx_tab_extras(const NoteApp *app, NoteCtxTabExtra *out) {
    if (!app || app->ctx_kind != CTX_TAB || !out) return 0;
    i32 tab_idx = (tab_h_is_valid(app->ctx_tab) && tab_h_to_idx0(app->ctx_tab) < app->tab_count)
                      ? tab_h_to_idx0(app->ctx_tab) : app->active_tab;
    const NoteTab *ctab = (app->tabs && tab_idx >= 0 && tab_idx < app->tab_count)
                              ? &app->tabs[tab_idx] : 0;
    i32 n = 0;
    if (ctab && n < CPOP_TAB_X_MAX) {
        out[n].label = note_ctx_tab_is_pinned(ctab) ? "Unpin Tab" : "Pin Tab";
        out[n].kind = CPOP_TAB_X_PIN;
        out[n].sc_cmd = CMD_NONE;
        n++;
    }
    if (ctab && app->active_tab >= 0 && app->active_tab < app->tab_count &&
        tab_idx != app->active_tab && n < CPOP_TAB_X_MAX) {
        out[n].label = "Compare with Active Tab";
        out[n].kind = CPOP_TAB_X_ACTIVE;
        out[n].sc_cmd = CMD_NONE;
        n++;
    } else if (n < CPOP_TAB_X_MAX) {
        out[n].label = "Compare\xE2\x80\xA6";
        out[n].kind = CPOP_TAB_X_PICK;
        out[n].sc_cmd = CMD_DIFF_COMPARE;
        n++;
    }
    if (ctab && ctab->path[0] && !ctab->is_scratch && n < CPOP_TAB_X_MAX) {
        out[n].label = "Compare with Saved";
        out[n].kind = CPOP_TAB_X_SAVED;
        out[n].sc_cmd = CMD_NONE;
        n++;
    }
    if (ctab && tab_idx + 1 < app->tab_count && n < CPOP_TAB_X_MAX) {
        out[n].label = "Close Tabs to the Right";
        out[n].kind = CPOP_TAB_X_CLOSE_R;
        out[n].sc_cmd = CMD_NONE;
        n++;
    }
    if (app->tab_count > 1 && n < CPOP_TAB_X_MAX) {
        out[n].label = "Close Saved Tabs";
        out[n].kind = CPOP_TAB_X_CLOSE_SAVE;
        out[n].sc_cmd = CMD_NONE;
        n++;
    }
    if (note_ctx_tab_has_real_path(ctab) && n < CPOP_TAB_X_MAX) {
        out[n].label = "Copy Path";
        out[n].kind = CPOP_TAB_X_COPY_PATH;
        out[n].sc_cmd = CMD_NONE;
        n++;
    }
    if (ctab && note_ctx_tab_basename(ctab).len > 0 && n < CPOP_TAB_X_MAX) {
        out[n].label = "Copy File Name";
        out[n].kind = CPOP_TAB_X_COPY_NAME;
        out[n].sc_cmd = CMD_NONE;
        n++;
    }
    if (note_ctx_tab_has_real_path(ctab) && n < CPOP_TAB_X_MAX) {
        out[n].label = "Reveal in File Manager";
        out[n].kind = CPOP_TAB_X_REVEAL;
        out[n].sc_cmd = CMD_NONE;
        n++;
    }
    if (ctab && n < CPOP_TAB_X_MAX) {
        out[n].label = "Split Right";
        out[n].kind = CPOP_TAB_X_SPLIT_R;
        out[n].sc_cmd = CMD_NONE;
        n++;
    }
    return n;
}

static void note_ctx_exec_tab_extra(NoteApp *app, i32 kind, f64 now_sec) {
    if (!app || kind == CPOP_TAB_X_NONE) return;
    i32 tab_idx = (tab_h_is_valid(app->ctx_tab) && tab_h_to_idx0(app->ctx_tab) < app->tab_count)
                      ? tab_h_to_idx0(app->ctx_tab) : app->active_tab;
    note_app_close_popover(app, 0);
    if (kind == CPOP_TAB_X_ACTIVE) {
        (void)note_diff_open_tabs(app, app->active_tab, tab_idx);
    } else if (kind == CPOP_TAB_X_PICK) {
        (void)note_cmd_exec(app, CMD_DIFF_COMPARE, now_sec);
    } else if (kind == CPOP_TAB_X_SAVED) {
        (void)note_diff_open_saved(app, tab_idx);
    } else if (kind == CPOP_TAB_X_PIN && tab_idx >= 0 && tab_idx < app->tab_count) {
        NoteTabV3Ext *ext = note_tab_v3_ensure(&app->tabs[tab_idx]);
        if (!ext) return;
        if (ext->pinned) {
            ext->pinned = 0;
            i32 pin_end = 0;
            for (i32 i = 0; i < app->tab_count; ++i) {
                if (note_ctx_tab_is_pinned(&app->tabs[i])) pin_end++;
            }
            if (tab_idx < pin_end) note_app_reorder_tab(app, tab_idx, pin_end);
            note_app_set_status(app, "Tab unpinned");
        } else {
            ext->pinned = 1;
            i32 pin_end = 0;
            for (i32 i = 0; i < app->tab_count; ++i) {
                if (i == tab_idx) continue;
                if (note_ctx_tab_is_pinned(&app->tabs[i])) pin_end++;
            }
            if (tab_idx != pin_end) note_app_reorder_tab(app, tab_idx, pin_end);
            note_app_set_status(app, "Tab pinned");
        }
    } else if (kind == CPOP_TAB_X_CLOSE_R && tab_idx >= 0 && tab_idx < app->tab_count) {
        for (i32 i = app->tab_count - 1; i > tab_idx; --i) {
            NoteTab *t = &app->tabs[i];
            if (!note_ctx_tab_is_pinned(t) && (t->is_scratch || t->is_diff || t->is_virtual_doc || !t->doc.dirty)) {
                note_app_close_tab(app, i, 1);
            }
        }
        for (i32 i = app->tab_count - 1; i > tab_idx; --i) {
            NoteTab *t = &app->tabs[i];
            if (!note_ctx_tab_is_pinned(t) && t->doc.dirty) {
                note_app_close_tab(app, i, 0);
                break;
            }
        }
    } else if (kind == CPOP_TAB_X_CLOSE_SAVE) {
        for (i32 i = app->tab_count - 1; i >= 0; --i) {
            if (app->tab_count <= 1) break;
            NoteTab *t = &app->tabs[i];
            if (!note_ctx_tab_is_pinned(t) && !t->is_scratch && !t->doc.dirty) {
                note_app_close_tab(app, i, 1);
            }
        }
    } else if (kind == CPOP_TAB_X_COPY_PATH && tab_idx >= 0 && tab_idx < app->tab_count) {
        NoteTab *t = &app->tabs[tab_idx];
        if (note_ctx_tab_has_real_path(t)) {
            os_clipboard_set(str_from_cstr(t->path));
            note_app_set_status(app, "Copied path");
        }
    } else if (kind == CPOP_TAB_X_COPY_NAME && tab_idx >= 0 && tab_idx < app->tab_count) {
        Str name = note_ctx_tab_basename(&app->tabs[tab_idx]);
        if (name.len > 0) {
            os_clipboard_set(name);
            note_app_set_status(app, "Copied file name");
        }
    } else if (kind == CPOP_TAB_X_REVEAL && tab_idx >= 0 && tab_idx < app->tab_count) {
        NoteTab *t = &app->tabs[tab_idx];
        if (note_ctx_tab_has_real_path(t)) {
            os_reveal_in_file_manager(t->path);
        }
    } else if (kind == CPOP_TAB_X_SPLIT_R && tab_idx >= 0 && tab_idx < app->tab_count) {
        note_split_set_secondary_tab(app, tab_idx);
        app->split_focus_right = 0;
    }
}

static u32 note_ctx_flag(const NoteApp *app) {
    if (!app) return 0;
    if (app->ctx_kind == CTX_EDITOR) return CMD_F_CTX_EDITOR;
    if (app->ctx_kind == CTX_TAB) return CMD_F_CTX_TAB;
    if (app->ctx_kind == CTX_TABLE) return CMD_F_CTX_TABLE;
    return 0;
}

static const NoteOverlay *note_ctx_overlay_get(const NoteApp *app) {
    if (!app || app->ctx_kind != CTX_OVERLAY || !app->overlays) return 0;
    i32 oi = overlay_h_to_idx0(app->ctx_ovl_idx);
    if (oi < 0 || oi >= app->overlay_count) return 0;
    return &app->overlays[oi];
}

static void note_ctx_exec_overlay(NoteApp *app, i32 idx) {
    const NoteOverlay *ov = note_ctx_overlay_get(app);
    if (!ov) {
        note_app_close_popover(app, 0);
        return;
    }
    i32 ovl_idx = overlay_h_to_idx0(app->ctx_ovl_idx);
    b32 has_author = (ov->author[0] != 0) ? 1 : 0;
    Str author_s = has_author ? str_clone(&app->frame, str_from_cstr(ov->author)) : STR_EMPTY;
    note_app_close_popover(app, 0);
    if (idx == CPOP_OVL_GOTO) {
        (void)note_overlays_goto(app, ovl_idx);
    } else if (idx == CPOP_OVL_DISMISS) {
        (void)note_overlays_remove(app, ovl_idx);
    } else if (has_author && idx == CPOP_OVL_AUTHOR) {
        (void)note_overlays_remove_by_author(app, author_s);
    } else {
        note_overlays_clear(app);
    }
}

static Str note_ctx_overlay_label(const NoteApp *app, const NoteOverlay *ov, i32 idx, b32 has_author,
                                  char *buf, isize cap, Arena *a) {
    if (idx == CPOP_OVL_GOTO) return note_tr(app, STR("Go to Annotation"));
    if (idx == CPOP_OVL_DISMISS) return note_tr(app, STR("Dismiss Annotation"));
    if (has_author && idx == CPOP_OVL_AUTHOR) {
        if (a) return str_fmt(a, "Dismiss All from %s", ov->author);
        cstr_fmt(buf, cap, "Dismiss All from %s", ov->author);
        return str_from_cstr(buf);
    }
    return note_tr(app, STR("Clear All Annotations"));
}

static const char *const kNoteCtxImageLabels[CPOP_IMG_COUNT] = {
    "Copy Image",
    "Copy Image Path",
    "Open Image",
};

static void note_ctx_exec_image(NoteApp *app, i32 idx) {
    if (!app) return;
    NoteTab *tab = note_app_active_tab(app);
    note_app_close_popover(app, 0);
    if (!tab || !tab->drag_img_path[0]) return;
    Str img_ref = str_from_cstr(tab->drag_img_path);
    if (idx == CPOP_IMG_COPY) {
        (void)note_copy_image_to_clipboard(app, tab, img_ref);
    } else if (idx == CPOP_IMG_COPY_PATH) {
        os_clipboard_set(img_ref);
        note_app_set_status(app, "Copied image path");
    } else if (idx == CPOP_IMG_OPEN) {
        note_open_inline_image(app, tab, img_ref);
    }
}

typedef struct {
    const char *label;
    NoteCmdId   cmd_id;
    b32         div_before;
} NoteCtxColSpec;

static const NoteCtxColSpec kNoteCtxTableCol[] = {
    { "Sort Column Ascending",  CMD_TABLE_SORT_ASC,         0 },
    { "Sort Column Descending", CMD_TABLE_SORT_DESC,        0 },
    { "Format: Auto",           CMD_TBL_COL_FMT_AUTO,       1 },
    { "Format: Text",           CMD_TBL_COL_FMT_TEXT,       0 },
    { "Format: Number",         CMD_TBL_COL_FMT_NUM,        0 },
    { "Format: Currency",       CMD_TBL_COL_FMT_CURRENCY,   0 },
    { "Format: Percent",        CMD_TBL_COL_FMT_PCT,        0 },
    { "Format: Date",           CMD_TBL_COL_FMT_DATE,       0 },
    { "Align Left",             CMD_TBL_COL_ALIGN_LEFT,     1 },
    { "Align Center",           CMD_TBL_COL_ALIGN_CENTER,   0 },
    { "Align Right",            CMD_TBL_COL_ALIGN_RIGHT,    0 },
    { "Trim Whitespace",        CMD_TBL_COL_TRIM,           1 },
    { "Fill Down",              CMD_TBL_COL_FILL_DOWN,      0 },
    { "Deduplicate Rows",       CMD_TBL_COL_DEDUPE,         0 },
    { "Drop Empty Rows",        CMD_TBL_COL_DROP_EMPTY,     0 },
    { "Insert Column Left",     CMD_TABLE_INSERT_COL_LEFT,  1 },
    { "Insert Column Right",    CMD_TABLE_INSERT_COL_RIGHT, 0 },
    { "Delete Column",          CMD_TABLE_DELETE_COL,       0 },
};

static i32 note_ctx_spell_count(const NoteApp *app) {
    if (!app || app->ctx_kind != CTX_EDITOR) return 0;
    const NoteAppV3State *v3 = note_app_v3_get(app);
    if (!v3 || !v3->ctx_has_spell) return 0;
    return i32_clamp(0, v3->ctx_spell_sug_count, NOTE_SPELL_MAX_SUGS) + CPOP_SPELL_EXTRA;
}

static void note_ctx_exec_spell(NoteApp *app, i32 idx, f64 now_sec) {
    if (!app || idx < 0) return;
    NoteAppV3State *v3 = (NoteAppV3State *)app->v3_app;
    if (!v3 || !v3->ctx_has_spell) {
        note_app_close_popover(app, 0);
        return;
    }
    i32 sug_cnt = i32_clamp(0, v3->ctx_spell_sug_count, NOTE_SPELL_MAX_SUGS);
    i64 slo = v3->ctx_spell_lo;
    i64 shi = v3->ctx_spell_hi;
    Str word = str_clone(&app->frame, str_from_cstr(v3->ctx_spell_word));
    Str sug = (idx < sug_cnt)
                  ? str_clone(&app->frame, str_from_cstr(v3->ctx_spell_sugs[idx]))
                  : STR_EMPTY;
    v3->ctx_has_spell = 0;
    v3->ctx_spell_sug_count = 0;
    note_app_close_popover(app, 0);
    if (idx < sug_cnt && sug.len > 0) {
        NoteTab *tab = note_app_active_tab(app);
        if (tab && !tab->is_diff && !tab->doc.is_binary) {
            i64 lo = i64_clamp(0, slo, tab->doc.total_bytes);
            i64 hi = i64_clamp(lo, shi, tab->doc.total_bytes);
            if (hi > lo) {
                tab->doc.sel_anchor = lo;
                tab->doc.cursor = hi;
                tab->doc.has_sel = 1;
                if (doc_insert_text(&tab->doc, sug, now_sec, 0)) {
                    note_cmd_mark_tab_edited(app, tab, now_sec);
                    app->fast_paint.valid = 0;
                }
            }
        }
    } else if (idx == sug_cnt) {
        note_spell_add_personal(app, word);
    } else if (idx == sug_cnt + 1) {
        note_spell_ignore_session(app, word);
    }
}

