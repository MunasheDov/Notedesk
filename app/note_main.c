/*
 * app/note_main.c — Cross-Platform NoteDesk Entry Point & Event-Driven Loop (Pure C11).
 *
 * Optimal TTU startup (config -> window -> DPI -> font -> Frame 1 -> deferred init),
 * event-based idle loop (zero renders on unchanged background timers), and instant close.
 */

#define BASE_PROF_IMPLEMENTATION
#include "base/base_os.h"
#include "base/base_prof.h"
#include "app/note_jobs.h"
#include "app/note_updater_guard.h"
#include "app/note_ui.h"
#include "app/note_agent.h"
#ifndef _WIN32
#include "gen/icon_data.h"
#endif

extern const u8 note_embedded_cjk_font[];
extern const u8 note_embedded_cjk_font_end[];

typedef struct {
    NoteApp *app;
    f32      refresh_hz;
} NoteResizeCtx;

static void note_live_resize_cb(void *ctx) {
    NoteResizeCtx *rc = (NoteResizeCtx *)ctx;
    if (!rc || !rc->app) return;
    NoteApp *app = rc->app;
    i32 rw = 0;
    i32 rh = 0;
    u32 *px = os_window_pixels(&rw, &rh);
    if (!px || rw <= 0 || rh <= 0) return;
    f32 ndpi = os_detect_dpi_scale();
    if (ndpi > 0.0f) app->dpi_scale = ndpi;
    OS_Input rinp = { .win_w = rw, .win_h = rh, .focused = 1, .visible = 1,
                      .refresh_hz = (rc->refresh_hz > 1.0f) ? rc->refresh_hz : OS_HZ_DEFAULT };
    SwCanvas canvas = {0};
    canvas_init(&canvas, px, rw, rh);
    b32 prev_skip = app->skip_bg_in_render;
    app->skip_bg_in_render = 1;
    (void)note_app_update_and_render(app, &rinp, &canvas, os_now_sec());
    app->fast_paint.valid = 0;
    app->pop_fast_paint.valid = 0;
    app->skip_bg_in_render = prev_skip;
    os_window_present();
}

enum {
    NOTE_CLI_MAX_ARGS     = 128,
    NOTE_CLI_ARENA_KB     = 32,
    NOTE_INDEX_STEP_MB    = 2,
    NOTE_BENCH_MSG_CAP    = 256,
    NOTE_BENCH_PREFIX_LEN = 16,
    NOTE_PROF_PREFIX_LEN  = 7,
    NOTE_IPC_PREFIX_LEN   = 12,
    NOTE_CTL_PREFIX_LEN   = 6,
    NOTE_EP_PREFIX_LEN    = 11,
    NOTE_CTL_INIT_CAP     = 4096,
    NOTE_CTL_CHUNK        = 16384,
    NOTE_CTL_GROW         = 2,
    NOTE_CTL_HDR_CAP      = 32,
    NOTE_CTL_ERR_CAP      = 1280,
    NOTE_Q_NONE           = 0,
    NOTE_Q_DBL            = 1,
    NOTE_Q_SGL            = 2,
    NOTE_Q_RAW            = 3,
};

typedef struct {
    b32                 show_help;
    b32                 reg_open_with;
    b32                 unreg_open_with;
    b32                 bench_startup;
    b32                 agent_stdio;
    b32                 agent_ipc;
    b32                 no_agent_ipc;
    b32                 ctl_mode;
    b32                 diff_mode;
    const char         *diff_left;
    const char         *diff_right;
    const char         *bench_out;
    const char         *prof_out;
    const char         *agent_ipc_ep;
    const char         *ctl_ep;
    const char *const  *ctl_args;
    isize               ctl_argc;
} NoteCliOpts;

static const f64 NOTE_INDEX_POLL_SEC       = 0.008;
static const f64 NOTE_AGENT_IPC_POLL_SEC   = 0.05;
static const f64 NOTE_UNDO_RETRY_SEC       = 0.10;
static const f64 NOTE_UNDO_PRUNE_DELAY_SEC = 2.0;
static const f64 NOTE_DEFERRED_PROBE_SEC   = 0.15;
static const f64 NOTE_TIP_DELAY_SEC        = 0.35;
static const f64 NOTE_TAB_TIP_DELAY_SEC    = 0.45;
static const f64 NOTE_TAB_TIP_WARM_DELAY   = 0.15;
static const f64 NOTE_TAB_TIP_WARM_WINDOW  = 0.60;
static const f64 NOTE_RECENT_TIP_DELAY_SEC = 0.20;
static const f64 NOTE_NS_TO_MS             = 1e-6;

static void note_min_deadline(f64 *dst, f64 cand) {
    if (cand > 0.0 && (*dst <= 0.0 || cand < *dst)) *dst = cand;
}

static f64 note_tab_hover_due_sec(const NoteApp *app) {
    if (!app || app->tab_hover_idx < 0 || app->tab_hover_since_sec <= 0.0) return 0.0;
    if (app->tab_preview_last_sec >= app->tab_hover_since_sec) return 0.0;
    b32 warm = (app->tab_preview_last_sec > 0.0 &&
                app->tab_hover_since_sec >= app->tab_preview_last_sec &&
                (app->tab_hover_since_sec - app->tab_preview_last_sec) <= NOTE_TAB_TIP_WARM_WINDOW);
    if (warm) {
        f64 due_warm = app->tab_hover_since_sec + NOTE_TAB_TIP_WARM_DELAY;
        if (app->last_render_sec < due_warm) return due_warm;
    }
    f64 due_cold = app->tab_hover_since_sec + NOTE_TAB_TIP_DELAY_SEC;
    return (app->last_render_sec < due_cold) ? due_cold : 0.0;
}

static f64 note_recent_hover_due_sec(const NoteApp *app) {
    if (!app || app->popover != POP_RECENT || app->recent_hover_idx < 0 ||
        app->recent_hover_since_sec <= 0.0) {
        return 0.0;
    }
    if (app->recent_preview_last_sec >= app->recent_hover_since_sec) return 0.0;
    f64 due = app->recent_hover_since_sec + NOTE_RECENT_TIP_DELAY_SEC;
    return (app->last_render_sec < due) ? due : 0.0;
}

static f64 note_next_timer_deadline(const NoteApp *app, b32 focused, f64 now) {
    f64 next_t = 0.0;
    if (app->config_save_state == CFG_SAVE_IMMEDIATE) return now;
    if (app->config_save_state == CFG_SAVE_DEBOUNCED && app->config_save_at > 0.0) note_min_deadline(&next_t, app->config_save_at);
    if (app->next_config_poll_t > 0.0) note_min_deadline(&next_t, app->next_config_poll_t);
    if (!app->undo_pruned && app->undo_prune_at_sec > 0.0) note_min_deadline(&next_t, app->undo_prune_at_sec);
    if (!app->deferred_probe_done && app->deferred_probe_at_sec > 0.0) note_min_deadline(&next_t, app->deferred_probe_at_sec);
    if (app->update_auto_check && !app->update_auto_checked && app->update_auto_check_at > 0.0) note_min_deadline(&next_t, app->update_auto_check_at);
    if (app->status_msg[0] && app->status_until_sec > 0.0) note_min_deadline(&next_t, app->status_until_sec);
    if (app->hover_tooltip.active && !app->hover_tooltip.visible_now && app->hover_tooltip.hover_since_sec > 0.0) note_min_deadline(&next_t, app->hover_tooltip.hover_since_sec + NOTE_TIP_DELAY_SEC);
    note_min_deadline(&next_t, note_tab_hover_due_sec(app));
    note_min_deadline(&next_t, note_recent_hover_due_sec(app));
    if (app->font_preview_due_sec > 0.0) note_min_deadline(&next_t, app->font_preview_due_sec);
    if (app->agent_ipc_active && os_ipc_wait_fd(&app->agent_ipc) < 0) note_min_deadline(&next_t, now + NOTE_AGENT_IPC_POLL_SEC);
    if (focused && app->focus == FOCUS_EDITOR && app->tw.caret_blink_sec > 0.0) {
        f64 p = app->tw.caret_blink_sec;
        f64 el = (now >= app->caret_blink_epoch) ? (now - app->caret_blink_epoch) : 0.0;
        note_min_deadline(&next_t, app->caret_blink_epoch + (f64)((i64)(el / p) + 1) * p);
    }
    for (i32 i = 0; i < app->tab_count; ++i) {
        const NoteTab *t = &app->tabs[i];
        if (!t->doc.fully_indexed) note_min_deadline(&next_t, now + NOTE_INDEX_POLL_SEC);
        if (t->is_scratch && t->doc.dirty && (t->doc.total_bytes > 0 || t->scratch_has_file)) note_min_deadline(&next_t, (t->scratch_dirty_since > 0.0 ? t->scratch_dirty_since : now) + app->tw.scratch_save_sec);
        if (t->doc.undo_dirty) {
            f64 due = (t->doc.undo_dirty_since > 0.0 ? t->doc.undo_dirty_since : now) + app->tw.undo_flush_sec;
            if (due <= now && note_jobs_undo_save_busy()) due = now + NOTE_UNDO_RETRY_SEC;
            note_min_deadline(&next_t, due);
        }
    }
    return next_t;
}

static b32 note_caret_will_flip(const NoteApp *app, b32 focused, f64 now) {
    b32 want = 0;
    if (app->focus == FOCUS_EDITOR && focused && app->tw.caret_blink_sec > 0.0) {
        f64 el = (now >= app->caret_blink_epoch) ? (now - app->caret_blink_epoch) : 0.0;
        want = ((((i64)(el / app->tw.caret_blink_sec)) & 1) == 0) ? 1 : 0;
    }
    return want != app->caret_visible;
}

static b32 note_hover_tip_due(const NoteApp *app, f64 now) {
    if (app->hover_tooltip.active && !app->hover_tooltip.visible_now &&
        app->hover_tooltip.hover_since_sec > 0.0 &&
        (now - app->hover_tooltip.hover_since_sec >= NOTE_TIP_DELAY_SEC)) {
        return 1;
    }
    f64 tab_due = note_tab_hover_due_sec(app);
    if (tab_due > 0.0 && now >= tab_due) return 1;
    f64 rec_due = note_recent_hover_due_sec(app);
    if (rec_due > 0.0 && now >= rec_due) return 1;
    return 0;
}

static void note_step_progressive_index(NoteApp *app, b32 *out_dirty) {
    if (!app || !app->tabs || app->tab_count <= 0) return;
    NoteTab *act = note_app_active_tab(app);
    i32 target = (act && !act->doc.fully_indexed) ? app->active_tab : IDX_NONE;
    for (i32 i = 0; target < 0 && i < app->tab_count; ++i) {
        if (!app->tabs[i].doc.fully_indexed) target = i;
    }
    if (target < 0) return;
    NoteDoc *d = &app->tabs[target].doc;
    i64 prev_lines = doc_total_lines(d);
    if (doc_index_step(d, MB(NOTE_INDEX_STEP_MB)) && target == app->active_tab &&
        (d->fully_indexed || doc_total_lines(d) != prev_lines)) {
        *out_dirty = 1;
    }
}

static void note_poll_agent_ipc(NoteApp *app, f64 now, b32 *out_dirty) {
    if (!app || !app->agent_ipc_active) return;
    (void)os_ipc_tick_tx(&app->agent_ipc, now);
    const u8 *req_data = 0;
    isize req_len = 0;
    if (!os_ipc_poll_req_view(&app->agent_ipc, &req_data, &req_len) || req_len <= 0) return;
    if (!app->agent_ipc_enabled) {
        Str msg = STR("ERR IPC agent interface is disabled by user\nEND\n");
        (void)os_ipc_reply(&app->agent_ipc, msg.data, msg.len);
        (void)os_ipc_tick_tx(&app->agent_ipc, now);
        return;
    }
    char *out_mem = (char *)os_mem_alloc((usize)NOTE_AGENT_OUT_CAP);
    if (!out_mem) return;
    StrBuf out_sb = sb_from_buf(out_mem, NOTE_AGENT_OUT_CAP);
    b32 quit = 0;
    i32 fb_w = 0;
    i32 fb_h = 0;
    const u32 *live_px = os_window_pixels(&fb_w, &fb_h);
    (void)note_agent_exec_batch_ex(app, str_make(req_data, req_len), &out_sb, &quit, now,
                                   live_px, fb_w, fb_h);
    (void)os_ipc_reply(&app->agent_ipc, out_sb.buf, out_sb.len);
    (void)os_ipc_tick_tx(&app->agent_ipc, now);
    os_mem_free(out_mem);
    *out_dirty = 1;
    if (quit) os_window_request_quit();
}

static void note_tick_flush_periodic(NoteApp *app, f64 now) {
    u32 deferred = 0u;
    for (i32 i = 0; app->tabs && i < app->tab_count; ++i) {
        NoteTab *t = &app->tabs[i];
        if (!t->doc.undo_dirty) continue;
        if (t->doc.undo_dirty_since <= 0.0) t->doc.undo_dirty_since = now;
        if (now - t->doc.undo_dirty_since < app->tw.undo_flush_sec) continue;
        b32 by_path = (!t->is_scratch || t->scratch_has_file) && t->path[0];
        note_undo_make_cache_path(app->cache_dir, by_path ? t->path : 0, by_path ? 0 : t->scratch_id,
                                  t->undo_cache_path, (isize)sizeof(t->undo_cache_path));
        if (!t->undo_cache_path[0] || note_jobs_save_undo_async(&t->doc, t->undo_cache_path)) {
            t->doc.undo_dirty = 0;
            t->doc.undo_dirty_since = 0.0;
        } else {
            t->doc.undo_dirty = 0;
            deferred |= (1u << (u32)i);
        }
    }
    note_app_flush_scratches_and_undo(app, now, 0);
    for (i32 i = 0; deferred && app->tabs && i < app->tab_count; ++i) {
        if (deferred & (1u << (u32)i)) app->tabs[i].doc.undo_dirty = 1;
    }
}

static void note_tick_background(NoteApp *app, f64 now, b32 *out_dirty) {
    PROF_BEGIN("note_bg_tick");
    app->last_time_sec = now;
    note_poll_agent_ipc(app, now, out_dirty);
    if (note_updater_poll(&app->updater)) *out_dirty = 1;
    note_upd_maybe_auto_check(app, now);

    b32 is_save = 0;
    i32 tab_idx = IDX_NONE;
    b32 accepted = 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *dlg_path = arena_push(scratch.arena, char, PATH_CAP);
    if (note_jobs_poll_dialog(&is_save, &tab_idx, &accepted, dlg_path, PATH_CAP)) {
        if (!is_save && app->pending_diff_open) {
            app->pending_diff_open = 0;
            if (accepted && dlg_path[0]) {
                i32 pick_ti = note_app_find_tab_by_uid(app, app->diff_pick_tab_uid);
                if (pick_ti < 0) pick_ti = app->active_tab;
                (void)note_diff_open_file(app, pick_ti, dlg_path,
                                          (app->diff_pick_side == 0) ? 0 : 1);
                *out_dirty = 1;
            }
        } else if (!is_save) {
            b32 replace_cur = app->pending_open_replace;
            app->pending_open_replace = 0;
            if (accepted && dlg_path[0]) {
                (void)note_app_open_path_ex(app, dlg_path, 0, replace_cur);
                *out_dirty = 1;
            }
        } else if (accepted && dlg_path[0]) {
            (void)note_app_finish_save_as(app, tab_idx, dlg_path);
            *out_dirty = 1;
        }
    }
    scratch_end(scratch);
    if (app->font_families) {
        isize fcnt = 0;
        if (note_jobs_poll_fonts(app->font_families, NOTE_MAX_FONT_FAMILIES, &fcnt)) {
            if (fcnt > 0) app->font_family_count = fcnt;
            app->font_families_loaded = 1;
            app->font_families_loading = 0;
            *out_dirty = 1;
        }
    }
    note_tick_flush_periodic(app, now);
    if (!app->undo_pruned && app->undo_prune_at_sec > 0.0 && now >= app->undo_prune_at_sec) {
        app->undo_pruned = 1;
        app->undo_prune_at_sec = 0.0;
        if (app->cache_dir[0]) note_jobs_prune_undo_async(app->cache_dir);
        note_app_prune_orphan_scratches(app);
    }
    if (app->config_save_state == CFG_SAVE_IMMEDIATE ||
        (app->config_save_state == CFG_SAVE_DEBOUNCED &&
         app->config_save_at > 0.0 && now >= app->config_save_at)) {
        if (!note_app_save_config(app)) *out_dirty = 1;
        app->config_save_state = CFG_SAVE_CLEAN;
        app->config_save_at = 0.0;
    }
    i64 prev_mtime = app->config_mtime_sec;
    u64 prev_hash = app->last_saved_cfg_hash;
    note_app_poll_config_reload(app, now);
    if (app->config_mtime_sec > 0 &&
        (app->config_mtime_sec != prev_mtime || app->last_saved_cfg_hash != prev_hash)) *out_dirty = 1;
    if (app->status_msg[0] && app->status_until_sec > 0.0 && now >= app->status_until_sec) {
        app->status_msg[0] = 0;
        app->status_until_sec = 0.0;
        *out_dirty = 1;
    }
    note_step_progressive_index(app, out_dirty);
    PROF_END();
}

static void note_open_cli_files(NoteApp *app) {
    if (!app) return;
    arena_reset(&app->frame);
    Str *args = arena_push(&app->frame, Str, NOTE_CLI_MAX_ARGS);
    isize argc = os_get_cli_args(&app->frame, args, NOTE_CLI_MAX_ARGS);
    for (isize i = 0; i < argc; ++i) {
        Str a = str_trim(args[i]);
        if (str_eq(a, STR("--diff"))) {
            i += 2;
            continue;
        }
        if (a.len <= 0 || a.data[0] == '-') continue;
        (void)note_app_open_path(app, str_to_cstr(&app->frame, a), 0);
    }
    arena_reset(&app->frame);
}

static void note_write_bench(const char *path, u64 t0, u64 t_app, u64 t_win, u64 t_font,
                             u64 t_ren, u64 t_pres, u64 t_cl0, u64 t_cl1) {
    if (!path || !path[0]) return;
    char msg[NOTE_BENCH_MSG_CAP];
    isize n = cstr_fmt(
        msg, (isize)sizeof(msg),
        "TTU_MS total=%.2f app=%.2f win=%.2f font=%.2f render=%.2f present=%.2f close=%.2f\n",
        (f64)(t_pres - t0) * NOTE_NS_TO_MS, (f64)(t_app - t0) * NOTE_NS_TO_MS,
        (f64)(t_win - t_app) * NOTE_NS_TO_MS, (f64)(t_font - t_win) * NOTE_NS_TO_MS,
        (f64)(t_ren - t_font) * NOTE_NS_TO_MS, (f64)(t_pres - t_ren) * NOTE_NS_TO_MS,
        (f64)(t_cl1 - t_cl0) * NOTE_NS_TO_MS);
    if (n > 0) (void)os_fs_write_file_atomic(path, (const u8 *)msg, n);
}

static void note_default_ipc_endpoint(const char *cache_dir, b32 create_dir, char *ep, isize cap) {
#ifdef _WIN32
    (void)cache_dir;
    (void)create_dir;
    cstr_copy_cstr(ep, cap, "\\\\.\\pipe\\notedesk_agent");
#else
    if (cache_dir && cache_dir[0]) {
        if (create_dir) os_fs_mkdir_p(cache_dir);
        isize n = cstr_fmt(ep, cap, "%s/agent.sock", cache_dir);
        if (n <= 0 || n >= cap) cstr_copy_cstr(ep, cap, "/tmp/notedesk_agent.sock");
    } else {
        cstr_copy_cstr(ep, cap, "/tmp/notedesk_agent.sock");
    }
#endif
}

static void note_start_agent_ipc(NoteApp *app, const char *override_ep) {
    if (!app) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *ep = arena_push(scratch.arena, char, PATH_CAP);
    if (override_ep && override_ep[0]) cstr_copy_cstr(ep, PATH_CAP, override_ep);
    else note_default_ipc_endpoint(app->cache_dir, 1, ep, PATH_CAP);
    if (os_ipc_listen(&app->agent_ipc, ep)) app->agent_ipc_active = 1;
    scratch_end(scratch);
}

static void note_sync_agent_ipc(NoteApp *app, const NoteCliOpts *opts,
                                b32 *io_prev_enabled, b32 *io_start_failed) {
    if (!app) return;
    if (opts && (opts->no_agent_ipc || opts->bench_startup)) return;
    b32 enabled = app->agent_ipc_enabled ? 1 : 0;
    b32 prev_en = io_prev_enabled ? *io_prev_enabled : enabled;
    if (io_prev_enabled) *io_prev_enabled = enabled;

    if (!enabled) {
        if (io_start_failed) *io_start_failed = 0;
        if (app->agent_ipc_active) {
            if (prev_en) {
                Str msg = STR("ERR IPC agent interface was turned off by user\nEND\n");
                os_ipc_abort_client(&app->agent_ipc, msg.data, msg.len);
            }
            os_window_set_extra_wait_fd_ex(IDX_NONE, 0);
            os_ipc_close(&app->agent_ipc);
            app->agent_ipc_active = 0;
        }
        return;
    }

    if (app->agent_ipc_active && !prev_en && !os_ipc_is_alive(&app->agent_ipc)) {
        os_window_set_extra_wait_fd_ex(IDX_NONE, 0);
        os_ipc_close(&app->agent_ipc);
        app->agent_ipc_active = 0;
    }
    if (!app->agent_ipc_active && (!io_start_failed || !*io_start_failed)) {
        note_start_agent_ipc(app, opts ? opts->agent_ipc_ep : 0);
        if (!app->agent_ipc_active && io_start_failed) *io_start_failed = 1;
    }
    if (app->agent_ipc_active) {
        os_window_set_extra_wait_fd_ex(os_ipc_wait_fd(&app->agent_ipc),
                                       os_ipc_want_write(&app->agent_ipc));
    }
}

static b32 note_ctl_append(u8 **buf, isize *len, isize *cap, const u8 *src, isize n) {
    if (n <= 0) return 1;
    if (*len > (isize)OS_IPC_LIT_MAX - n) return 0;
    isize need = *len + n;
    if (need > *cap) {
        isize ncap = (*cap > 0) ? *cap : NOTE_CTL_INIT_CAP;
        while (ncap < need) {
            ncap = (ncap > (isize)OS_IPC_LIT_MAX / NOTE_CTL_GROW)
                       ? (isize)OS_IPC_LIT_MAX : (ncap * NOTE_CTL_GROW);
        }
        u8 *nb = (u8 *)os_mem_realloc(*buf, (usize)ncap + 1);
        if (!nb) return 0;
        *buf = nb;
        *cap = ncap;
    }
    mem_copy(*buf + *len, src, (usize)n);
    *len += n;
    (*buf)[*len] = 0;
    return 1;
}

static b32 note_ctl_read_stdin(u8 **out_buf, isize *out_len) {
    *out_buf = 0;
    *out_len = 0;
    isize cap = NOTE_CTL_INIT_CAP;
    isize len = 0;
    u8 *buf = (u8 *)os_mem_alloc((usize)cap + 1);
    if (!buf) return 0;
    for (;;) {
        if (cap - len < NOTE_CTL_CHUNK && cap < (isize)OS_IPC_LIT_MAX) {
            isize ncap = isize_min(cap * NOTE_CTL_GROW, (isize)OS_IPC_LIT_MAX);
            u8 *nb = (u8 *)os_mem_realloc(buf, (usize)ncap + 1);
            if (!nb) {
                os_mem_free(buf);
                return 0;
            }
            buf = nb;
            cap = ncap;
        }
        isize avail = cap - len;
        if (avail <= 0) {
            os_mem_free(buf);
            return 0;
        }
        isize got = os_stdio_read(buf + len, isize_min((isize)NOTE_CTL_CHUNK, avail));
        if (got <= 0) break;
        len += got;
    }
    buf[len] = 0;
    *out_buf = buf;
    *out_len = len;
    return 1;
}

static b32 note_ctl_resp_has_err(const u8 *resp, isize resp_len) {
    if (!resp || resp_len <= 0) return 1;
    isize p = 0;
    while (p < resp_len) {
        isize eol = p;
        while (eol < resp_len && resp[eol] != '\n') eol++;
        isize lend = eol;
        if (lend > p && resp[lend - 1] == '\r') lend--;
        Str line = str_make(resp + p, lend - p);
        p = (eol < resp_len) ? (eol + 1) : resp_len;
        if (str_starts_with(line, STR("DATA_BEGIN "))) {
            i64 dlen = 0;
            if (str_parse_i64(str_slice(line, STR("DATA_BEGIN ").len, line.len), &dlen) && dlen >= 0) {
                p = isize_min(resp_len, p + (isize)dlen);
                if (p < resp_len && resp[p] == '\r') p++;
                if (p < resp_len && resp[p] == '\n') p++;
                while (p < resp_len && resp[p] != '\n') p++;
                if (p < resp_len) p++;
            }
            continue;
        }
        if (str_starts_with(line, STR("ERR "))) return 1;
    }
    return 0;
}

static i32 note_run_ctl(const NoteCliOpts *opts) {
    ArenaTemp scr = scratch_begin(0, 0);
    char *ep = arena_push(scr.arena, char, PATH_CAP);
    if (opts && opts->ctl_ep && opts->ctl_ep[0]) {
        cstr_copy_cstr(ep, PATH_CAP, opts->ctl_ep);
    } else {
        char *cdir = arena_push(scr.arena, char, PATH_CAP);
        os_get_app_dir(OS_DIR_CACHE, "notedesk", cdir, PATH_CAP);
        note_default_ipc_endpoint(cdir, 0, ep, PATH_CAP);
    }

    u8 *req = 0;
    isize req_len = 0;
    isize req_cap = 0;
    b32 build_ok = 1;
    if (!opts || opts->ctl_argc <= 0) {
        build_ok = note_ctl_read_stdin(&req, &req_len);
        req_cap = req_len;
    } else {
        u8 *joined = 0;
        isize jlen = 0;
        isize jcap = 0;
        for (isize i = 0; i < opts->ctl_argc && build_ok; ++i) {
            if (i > 0) build_ok = note_ctl_append(&joined, &jlen, &jcap, (const u8 *)" ", 1);
            if (build_ok) {
                Str a = str_from_cstr(opts->ctl_args[i]);
                build_ok = note_ctl_append(&joined, &jlen, &jcap, a.data, a.len);
            }
        }
        u8 *stdin_buf = 0;
        isize stdin_len = 0;
        b32 stdin_read = 0;
        u8 qm = NOTE_Q_NONE;
        isize seg = 0;
        for (isize i = 0; i < jlen && build_ok; ++i) {
            u8 ch = joined[i];
            if (qm == NOTE_Q_DBL) {
                if (ch == '\\' && i + 1 < jlen) {
                    i++;
                    continue;
                }
                if (ch == '"') qm = NOTE_Q_NONE;
                continue;
            }
            if (qm == NOTE_Q_SGL || qm == NOTE_Q_RAW) {
                if ((qm == NOTE_Q_SGL && ch == '\'') || (qm == NOTE_Q_RAW && ch == '"')) qm = NOTE_Q_NONE;
                continue;
            }
            if ((ch == 'r' || ch == 'R') && i + 1 < jlen && joined[i + 1] == '"' &&
                (i == 0 || ascii_is_space(joined[i - 1]) || joined[i - 1] == ';')) {
                qm = NOTE_Q_RAW;
                i++;
                continue;
            }
            if (ch == '"' || ch == '\'') {
                qm = (ch == '"') ? NOTE_Q_DBL : NOTE_Q_SGL;
                continue;
            }
            if (ch == '@' && i + 1 < jlen && joined[i + 1] == '-') {
                b32 lb = (i == 0 || ascii_is_space(joined[i - 1]) || joined[i - 1] == ';');
                b32 rb = (i + 2 == jlen || ascii_is_space(joined[i + 2]) || joined[i + 2] == ';');
                if (lb && rb) {
                    if (!stdin_read) {
                        build_ok = note_ctl_read_stdin(&stdin_buf, &stdin_len);
                        stdin_read = 1;
                    }
                    if (build_ok) build_ok = note_ctl_append(&req, &req_len, &req_cap, joined + seg, i - seg);
                    if (build_ok) {
                        char hdr[NOTE_CTL_HDR_CAP];
                        isize hlen = cstr_fmt(hdr, (isize)sizeof(hdr), "@%lld\n", (i64)stdin_len);
                        build_ok = note_ctl_append(&req, &req_len, &req_cap, (const u8 *)hdr, hlen);
                    }
                    if (build_ok && stdin_len > 0) build_ok = note_ctl_append(&req, &req_len, &req_cap, stdin_buf, stdin_len);
                    seg = i + 2;
                    i++;
                }
            }
        }
        if (build_ok && seg < jlen) build_ok = note_ctl_append(&req, &req_len, &req_cap, joined + seg, jlen - seg);
        os_mem_free(stdin_buf);
        os_mem_free(joined);
    }

    i32 rc = 1;
    u8 *resp = 0;
    isize resp_len = 0;
    if (!build_ok || !req || req_len <= 0) {
        Str err = STR("ERR CTL empty or oversized command\n");
        (void)os_stdio_write(err.data, err.len);
        goto ctl_done;
    }
    if (!os_ipc_batch_complete(req, req_len)) {
        Str end_s = STR("; END\n");
        if (!note_ctl_append(&req, &req_len, &req_cap, end_s.data, end_s.len)) {
            Str err = STR("ERR CTL request too large\n");
            (void)os_stdio_write(err.data, err.len);
            goto ctl_done;
        }
    }
    b32 ok = os_ipc_connect_send(ep, req, req_len, &resp, &resp_len);
    if (!ok) {
        char *ebuf = arena_push(scr.arena, char, NOTE_CTL_ERR_CAP);
        isize elen = cstr_fmt(ebuf, NOTE_CTL_ERR_CAP, "ERR cannot connect to NoteDesk agent IPC at %s\n", ep);
        if (elen > 0) (void)os_stdio_write((const u8 *)ebuf, elen);
        goto ctl_done;
    }
    if (resp && resp_len > 0) (void)os_stdio_write(resp, resp_len);
    rc = note_ctl_resp_has_err(resp, resp_len) ? 1 : 0;

ctl_done:
    os_mem_free(req);
    os_mem_free(resp);
    scratch_end(scr);
    os_scratch_release();
    return rc;
}

static void note_init_fonts(NoteApp *app) {
    ArenaTemp scratch = scratch_begin(0, 0);
    char *exe_dir = arena_push(scratch.arena, char, PATH_CAP);
    os_get_app_dir(OS_DIR_EXE, "notedesk", exe_dir, PATH_CAP);
    os_font_set_embedded_cjk(note_embedded_cjk_font,
                             (usize)(note_embedded_cjk_font_end - note_embedded_cjk_font));
    os_font_init(exe_dir);
    scratch_end(scratch);
    (void)os_font_set_mono_family(app->editor_font);
    (void)os_font_set_code_family(app->code_font);
    os_font_set_render_mode(app->font_render_mode);
}

static i32 note_run_app(const NoteCliOpts *opts) {
    if (opts && opts->show_help) {
        Str help = note_agent_usage_text();
        (void)os_stdio_write(help.data, help.len);
        Str reg_help = STR(
            "\nOS INTEGRATION:\n"
            "  --register                 Register NoteDesk in OS \"Open With\" menu and exit\n"
            "  --unregister               Remove NoteDesk from OS \"Open With\" menu and exit\n"
        );
        (void)os_stdio_write(reg_help.data, reg_help.len);
        return 0;
    }
    if (opts && (opts->reg_open_with || opts->unreg_open_with)) {
        b32 unreg = opts->unreg_open_with ? 1 : 0;
        b32 ok = note_app_register_open_with(0, unreg);
        Str msg = ok
            ? (unreg ? STR("OK unregistered Open With\n") : STR("OK registered Open With\n"))
            : (unreg ? STR("ERR failed to unregister Open With\n") : STR("ERR failed to register Open With\n"));
        (void)os_stdio_write(msg.data, msg.len);
        os_scratch_release();
        return ok ? 0 : 1;
    }
    if (opts && opts->ctl_mode) return note_run_ctl(opts);
    b32 bench_startup = opts ? opts->bench_startup : 0;
    const char *bench_out = opts ? opts->bench_out : 0;
    const char *prof_out = opts ? opts->prof_out : 0;
    if (prof_out && prof_out[0]) prof_init(prof_out, "NoteDesk", "main");
    u64 t0 = os_now_ns();
    NoteApp *app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    if (!app) {
        prof_shutdown();
        return 1;
    }
    note_app_init(app);
    u64 t_app = os_now_ns();

    if (opts && opts->agent_stdio) {
        note_init_fonts(app);
        note_open_cli_files(app);
        if (opts->diff_mode && opts->diff_left && opts->diff_right) (void)note_diff_open_files(app, opts->diff_left, opts->diff_right);
        i32 rc = note_agent_run_stdio(app);
        note_jobs_wait_undo_save();
        note_app_flush_scratches_and_undo(app, os_now_sec(), 1);
        if (app->config_save_state != CFG_SAVE_CLEAN) {
            note_app_save_config(app);
            app->config_save_state = CFG_SAVE_CLEAN;
        }
        for (i32 i = 0; app->tabs && i < app->tab_count; ++i) note_tab_free_diff_snaps(&app->tabs[i]);
        note_app_shutdown(app);
        os_font_shutdown();
        os_mem_free(app);
        os_scratch_release();
        prof_shutdown();
        return rc;
    }

    if (!bench_startup &&
        note_upd_boot_check(app->cache_dir, app->update_rollback_notice,
                            (isize)sizeof(app->update_rollback_notice))) {
        os_fast_exit(0);
    }

    i32 init_w = (app->saved_win.w > 0) ? app->saved_win.w : app->tw.default_win_w;
    i32 init_h = (app->saved_win.h > 0) ? app->saved_win.h : app->tw.default_win_h;
    os_window_set_initial_placement(&app->saved_win);
    os_window_set_custom_chrome(1);
    os_window_set_start_hidden(1);
    {
        const ThemePalette *th0 = note_theme_get(app->theme_id);
        b32 dark0 = (app->theme_id != THEME_LIGHT) ? 1 : 0;
        u32 brd0 = ((u32)th0->bar_border.r << 16) | ((u32)th0->bar_border.g << 8) | (u32)th0->bar_border.b;
        u32 bg0 = ((u32)th0->bg.r << 16) | ((u32)th0->bg.g << 8) | (u32)th0->bg.b;
        os_window_set_frame_theme(dark0, brd0);
        os_window_set_bg_color(bg0);
    }
    if (!os_window_init(init_w, init_h, "NoteDesk")) {
        note_app_shutdown(app);
        os_mem_free(app);
        os_scratch_release();
        prof_shutdown();
        return 1;
    }
    NoteResizeCtx resize_ctx = { app, OS_HZ_DEFAULT };
    os_window_set_resize_cb(note_live_resize_cb, &resize_ctx);
    u64 t_win = os_now_ns();

    f32 dpi = os_detect_dpi_scale();
    if (dpi > 0.0f) app->dpi_scale = dpi;
    note_init_fonts(app);
    u64 t_font = os_now_ns();

    note_open_cli_files(app);
    if (opts && opts->diff_mode && opts->diff_left && opts->diff_right) {
        (void)note_diff_open_files(app, opts->diff_left, opts->diff_right);
    }
    note_app_sync_window_title(app);
    if (opts && opts->agent_ipc && !opts->no_agent_ipc) app->agent_ipc_enabled = 1;
    b32 ipc_prev_enabled = app->agent_ipc_enabled ? 1 : 0;
    b32 ipc_start_failed = 0;
    i32 fb_w = 0;
    i32 fb_h = 0;
    u32 *pixels = os_window_pixels(&fb_w, &fb_h);
    OS_Input inp = { .win_w = fb_w, .win_h = fb_h, .focused = 1, .visible = 1,
                     .mouse_x = IDX_NONE, .mouse_y = IDX_NONE,
                     .mouse_in_window = 0, .refresh_hz = OS_HZ_DEFAULT };
    OS_LoopConfig loop_cfg = {0};
    OS_Loop loop = {0};
    f64 now0 = os_now_sec();
    app->last_time_sec = now0;
    app->caret_blink_epoch = now0;
    u64 t_ren = 0;
    u64 t_pres = 0;
    if (pixels && fb_w > 0 && fb_h > 0) {
        SwCanvas canvas = {0};
        canvas_init(&canvas, pixels, fb_w, fb_h);
        app->skip_bg_in_render = 1;
        PROF_BEGIN("note_frame");
        loop.animating = note_app_update_and_render(app, &inp, &canvas, now0);
        PROF_END();
        app->skip_bg_in_render = 0;
        if (app->immediate_redraw) {
            loop.immediate = 1;
            app->immediate_redraw = 0;
        }
        t_ren = os_now_ns();
        PROF_BEGIN("note_present");
        os_window_show();
        os_window_present();
        PROF_END();
        t_pres = os_now_ns();
        loop.initialized = 1;
        loop.last_present_t = now0;
        os_loop_snap(&loop, &inp);
    } else {
        os_window_show();
        t_ren = os_now_ns();
        t_pres = t_ren;
        loop.dirty = 1;
    }
    if (bench_startup) os_window_request_quit();
    b32 first_loop_done = 0;
    while (!os_window_should_close()) {
        if (first_loop_done && !app->deferred_init_done) {
            app->deferred_init_done = 1;
#ifndef _WIN32
            os_set_window_icon(kNoteWindowIcons, countof(kNoteWindowIcons));
#endif
            f64 t_def = os_now_sec();
            app->deferred_probe_at_sec = t_def + NOTE_DEFERRED_PROBE_SEC;
            if ((app->cache_dir[0] || app->scratch_dir[0]) && !app->undo_pruned) app->undo_prune_at_sec = t_def + NOTE_UNDO_PRUNE_DELAY_SEC;
            note_upd_mark_healthy(app->cache_dir, 0);
            if (app->update_rollback_notice[0]) {
                note_app_set_status(app, app->update_rollback_notice);
                app->update_rollback_notice[0] = 0;
                loop.dirty = 1;
            }
            if (!bench_startup && app->update_auto_check && !app->update_auto_checked) app->update_auto_check_at = t_def + NOTE_UPD_AUTO_DELAY_SEC;
        } else if (app->deferred_init_done && !app->deferred_probe_done &&
                   app->deferred_probe_at_sec > 0.0 && os_now_sec() >= app->deferred_probe_at_sec) {
            app->deferred_probe_done = 1;
            app->deferred_probe_at_sec = 0.0;
            os_window_prewarm();
            inp.refresh_hz = os_window_refresh_hz();
            resize_ctx.refresh_hz = inp.refresh_hz;
            OS_FontRenderMode prev_eff = os_font_effective_render_mode();
            i32 prev_ppi = os_font_screen_info().ppi;
            os_font_refresh_screen_info();
            if (os_font_effective_render_mode() != prev_eff || os_font_screen_info().ppi != prev_ppi) loop.dirty = 1;
        }
        if (app->deferred_init_done) note_sync_agent_ipc(app, opts, &ipc_prev_enabled, &ipc_start_failed);
        first_loop_done = 1;
        f64 now = 0.0;
        f64 next_timer = note_next_timer_deadline(app, inp.focused, os_now_sec());
        b32 synth_wake = (app->has_synth_inp || app->synth_click_release_pending) ? 1 : 0;
        if (synth_wake) {
            loop.dirty = 1;
            loop.immediate = 1;
        }
        b32 woke = note_jobs_take_wakeup() || synth_wake;
        OS_Loop prev_loop = loop;
        OS_StepAction act = os_loop_step(&loop, &loop_cfg, &inp, woke, next_timer, &now);
        if (os_window_should_close()) break;
        if (inp.mouse_x != prev_loop.prev_mouse_x || inp.mouse_y != prev_loop.prev_mouse_y) app->has_synth_mouse = 0;
        if (app->agent_ipc_active) {
            b32 ipc_dirty = 0;
            note_poll_agent_ipc(app, now, &ipc_dirty);
            if (os_window_should_close()) break;
            if (ipc_dirty || app->has_synth_inp || app->synth_click_release_pending) {
                loop.dirty = 1;
                if (act != OS_STEP_RENDER || app->has_synth_inp || app->synth_click_release_pending) {
                    loop.immediate = 1;
                }
            }
            note_sync_agent_ipc(app, opts, &ipc_prev_enabled, &ipc_start_failed);
        }
        if (inp.exposed) {
            f32 ndpi = os_detect_dpi_scale();
            if (ndpi > 0.0f && ndpi != app->dpi_scale) {
                app->dpi_scale = ndpi;
                loop.dirty = 1;
            }
        }
        if (act == OS_STEP_RENDER) {
            b32 need_render = prev_loop.dirty || prev_loop.immediate || prev_loop.animating ||
                              loop.dirty || os_loop_input_changed(&prev_loop, &inp) ||
                              app->has_synth_inp || app->synth_click_release_pending ||
                              note_caret_will_flip(app, inp.focused, now) ||
                              note_hover_tip_due(app, now) ||
                              (app->font_preview_due_sec > 0.0 && now >= app->font_preview_due_sec);
            b32 bg_ran = 0;
            if (!need_render) {
                b32 bg_dirty = 0;
                note_tick_background(app, now, &bg_dirty);
                bg_ran = 1;
                if (os_window_should_close()) break;
                need_render = bg_dirty;
            }
            if (need_render) {
                loop.dirty = 0;
                u32 *fb = os_window_pixels(&fb_w, &fb_h);
                if (fb && fb_w > 0 && fb_h > 0) {
                    SwCanvas canvas = {0};
                    canvas_init(&canvas, fb, fb_w, fb_h);
                    app->skip_bg_in_render = 1;
                    PROF_BEGIN("note_frame");
                    loop.animating = note_app_update_and_render(app, &inp, &canvas, now);
                    PROF_END();
                    app->skip_bg_in_render = 0;
                    if (app->immediate_redraw) {
                        loop.immediate = 1;
                        app->immediate_redraw = 0;
                    }
                    PROF_BEGIN("note_present");
                    if (app->present_rect_count > 0) os_window_present_rects(app->present_rects, app->present_rect_count);
                    else os_window_present();
                    PROF_END();
                    if (!bg_ran) {
                        b32 post_dirty = 0;
                        note_tick_background(app, now, &post_dirty);
                        if (post_dirty) loop.dirty = 1;
                    }
                    if (app->config_save_state == CFG_SAVE_IMMEDIATE) {
                        if (!note_app_save_config(app)) loop.dirty = 1;
                        app->config_save_state = CFG_SAVE_CLEAN;
                        app->config_save_at = 0.0;
                    }
                }
            }
        } else if (act == OS_STEP_TIMER_ONLY) {
            note_tick_background(app, now, &loop.dirty);
        }
    }

    os_window_set_resize_cb(0, 0);
    u64 t_cl0 = os_now_ns();
    OS_WindowPlacement final_wp = {0};
    b32 got_wp = os_window_get_placement(&final_wp);
    os_window_hide();
    note_jobs_wait_undo_save();
    note_app_flush_scratches_and_undo(app, os_now_sec(), 1);
    b32 wp_changed = got_wp && (final_wp.x != app->loaded_win.x || final_wp.y != app->loaded_win.y ||
                                final_wp.w != app->loaded_win.w || final_wp.h != app->loaded_win.h ||
                                final_wp.has_pos != app->loaded_win.has_pos ||
                                final_wp.maximized != app->loaded_win.maximized);
    if (got_wp) app->saved_win = final_wp;
    if (app->config_save_state != CFG_SAVE_CLEAN || wp_changed || app->restore_session) {
        note_app_save_config(app);
        app->config_save_state = CFG_SAVE_CLEAN;
    }
    if (app->agent_ipc_active) {
        os_window_set_extra_wait_fd_ex(IDX_NONE, 0);
        os_ipc_close(&app->agent_ipc);
        app->agent_ipc_active = 0;
    }
    prof_shutdown();

    char bench_path[PATH_CAP];
    bench_path[0] = 0;
    if (bench_startup) {
        if (bench_out && bench_out[0]) cstr_copy_cstr(bench_path, PATH_CAP, bench_out);
        else if (app->cache_dir[0]) {
            isize blen = cstr_fmt(bench_path, PATH_CAP, "%s/bench_startup.txt", app->cache_dir);
            if (blen <= 0 || blen >= PATH_CAP) bench_path[0] = 0;
        } else cstr_copy_cstr(bench_path, PATH_CAP, "bench_startup.txt");
        if (!bench_out && app->cache_dir[0]) os_fs_mkdir_p(app->cache_dir);
    }

#if !defined(__SANITIZE_ADDRESS__) && !defined(NOTE_CLEAN_SHUTDOWN)
    if (bench_startup) note_write_bench(bench_path, t0, t_app, t_win, t_font, t_ren, t_pres, t_cl0, os_now_ns());
    os_fast_exit(0);
#else
    for (i32 i = 0; app->tabs && i < app->tab_count; ++i) note_tab_free_diff_snaps(&app->tabs[i]);
    note_app_shutdown(app);
    note_jobs_shutdown();
    os_font_shutdown();
    os_window_shutdown();
    os_mem_free(app);
    os_scratch_release();
    if (bench_startup) note_write_bench(bench_path, t0, t_app, t_win, t_font, t_ren, t_pres, t_cl0, os_now_ns());
#endif
    return 0;
}

static void note_parse_cli_args(NoteCliOpts *opts, const char *const *argv, isize argc,
                                const char **ctl_buf, isize ctl_cap) {
    if (!opts || !argv) return;
    opts->ctl_args = ctl_buf;
    opts->ctl_argc = 0;
    for (isize i = 0; i < argc; ++i) {
        const char *arg = argv[i];
        if (!arg || !arg[0]) continue;
        if (opts->ctl_mode) {
            if (cstr_eq(arg, "--endpoint") && i + 1 < argc) opts->ctl_ep = argv[++i];
            else if (cstr_starts_with(arg, "--endpoint=")) opts->ctl_ep = arg + NOTE_EP_PREFIX_LEN;
            else if (ctl_buf && opts->ctl_argc < ctl_cap) ctl_buf[opts->ctl_argc++] = arg;
            continue;
        }
        if (cstr_eq(arg, "--ctl")) opts->ctl_mode = 1;
        else if (cstr_starts_with(arg, "--ctl=")) {
            opts->ctl_mode = 1;
            opts->ctl_ep = arg + NOTE_CTL_PREFIX_LEN;
        } else if (cstr_eq(arg, "--endpoint") && i + 1 < argc) opts->ctl_ep = argv[++i];
        else if (cstr_starts_with(arg, "--endpoint=")) opts->ctl_ep = arg + NOTE_EP_PREFIX_LEN;
        else if (cstr_eq(arg, "-h") || cstr_eq(arg, "--help") || cstr_eq(arg, "--usage")) opts->show_help = 1;
        else if (cstr_eq(arg, "--register")) opts->reg_open_with = 1;
        else if (cstr_eq(arg, "--unregister")) opts->unreg_open_with = 1;
        else if (cstr_eq(arg, "--bench-startup")) opts->bench_startup = 1;
        else if (cstr_starts_with(arg, "--bench-startup=")) {
            opts->bench_startup = 1;
            opts->bench_out = arg + NOTE_BENCH_PREFIX_LEN;
        } else if (cstr_starts_with(arg, "--prof=")) opts->prof_out = arg + NOTE_PROF_PREFIX_LEN;
        else if (cstr_eq(arg, "--agent")) opts->agent_stdio = 1;
        else if (cstr_eq(arg, "--agent-ipc")) opts->agent_ipc = 1;
        else if (cstr_starts_with(arg, "--agent-ipc=")) {
            opts->agent_ipc = 1;
            opts->agent_ipc_ep = arg + NOTE_IPC_PREFIX_LEN;
        } else if (cstr_eq(arg, "--no-agent-ipc")) opts->no_agent_ipc = 1;
        else if (cstr_eq(arg, "--diff") && i + 2 < argc) {
            opts->diff_mode = 1;
            opts->diff_left = argv[++i];
            opts->diff_right = argv[++i];
        }
    }
}

#ifdef _WIN32
void __stdcall ExitProcess(u32 exit_code);
void WinMainCRTStartup(void) {
    Arena cli_a = arena_create(KB(NOTE_CLI_ARENA_KB));
    Str *args = arena_push(&cli_a, Str, NOTE_CLI_MAX_ARGS);
    isize argc = os_get_cli_args(&cli_a, args, NOTE_CLI_MAX_ARGS);
    const char **cargs = arena_push(&cli_a, const char *, NOTE_CLI_MAX_ARGS);
    const char **ctl_buf = arena_push(&cli_a, const char *, NOTE_CLI_MAX_ARGS);
    for (isize i = 0; i < argc; ++i) cargs[i] = str_to_cstr(&cli_a, args[i]);
    NoteCliOpts opts = {0};
    note_parse_cli_args(&opts, cargs, argc, ctl_buf, NOTE_CLI_MAX_ARGS);
    i32 rc = note_run_app(&opts);
    arena_destroy(&cli_a);
    ExitProcess((u32)rc);
}
#else
int main(int argc, char **argv) {
    NoteCliOpts opts = {0};
    isize n = (argc > 1) ? (isize)(argc - 1) : 0;
    const char **ctl_buf = (n > 0) ? (const char **)os_mem_alloc((usize)n * sizeof(const char *)) : 0;
    if (n > 0) note_parse_cli_args(&opts, (const char *const *)(argv + 1), n, ctl_buf, n);
    i32 rc = note_run_app(&opts);
    os_mem_free(ctl_buf);
    return (int)rc;
}
#endif
