#pragma once

/*
 * app/note_agent_diff.h — Agent Control Protocol Commands for Diff / Compare Mode (Pure C11).
 *
 * Included by app/note_agent.h after app/note_agent_ckpt.h.
 * Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

#include "app/note_diff.h"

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
        i64 a = 0;
        i64 b = 0;
        if (c->argc < NOTE_AGENT_ARG_THREE ||
            !str_parse_i64(c->argv[1], &a) || !str_parse_i64(c->argv[2], &b) ||
            a < 0 || b < 0 || a >= (i64)c->app->tab_count || b >= (i64)c->app->tab_count) {
            return agent_err(c->out, "DIFF_TABS", "invalid tab indices");
        }
        if (c->app->tabs[a].is_diff || c->app->tabs[b].is_diff) {
            return agent_err(c->out, "DIFF_TABS", "cannot compare diff tabs");
        }
        if (!note_diff_open_tabs(c->app, (i32)a, (i32)b)) {
            return agent_err(c->out, "DIFF_TABS", "failed to open diff");
        }
        c->app->fast_paint.valid = 0;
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
        c->app->fast_paint.valid = 0;
        agent_diff_emit_summary(c->out, "DIFF_OPEN", c->app, note_diff_get(c->app));
        return 1;
    }
    if (agent_is(cmd, "DIFF_SAVED")) {
        if (!tab) return agent_err(c->out, "DIFF_SAVED", "no active tab");
        if (!note_diff_open_saved(c->app, c->target_tab)) {
            return agent_err(c->out, "DIFF_SAVED", "failed to compare with saved file");
        }
        c->app->fast_paint.valid = 0;
        agent_diff_emit_summary(c->out, "DIFF_SAVED", c->app, note_diff_get(c->app));
        return 1;
    }
    if (agent_is(cmd, "DIFF_CLIPBOARD")) {
        if (!tab) return agent_err(c->out, "DIFF_CLIPBOARD", "no active tab");
        if (!note_diff_open_clipboard(c->app, c->target_tab)) {
            return agent_err(c->out, "DIFF_CLIPBOARD", "failed to compare with clipboard");
        }
        c->app->fast_paint.valid = 0;
        agent_diff_emit_summary(c->out, "DIFF_CLIPBOARD", c->app, note_diff_get(c->app));
        return 1;
    }
    if (agent_is(cmd, "DIFF_CLOSE")) {
        i32 closed_tab = note_diff_is_active(c->app) ? c->app->active_tab : IDX_NONE;
        note_diff_close(c->app);
        c->app->fast_paint.valid = 0;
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
        c->app->fast_paint.valid = 0;
        sb_fmt(c->out, "OK %s hunk=%d count=%d tab=%d\n", tag,
               dv ? dv->cur_hunk : IDX_NONE, dv ? dv->hunk_count : 0,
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
        c->app->fast_paint.valid = 0;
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
        c->app->fast_paint.valid = 0;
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
               dv ? dv->cur_hunk : IDX_NONE,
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
