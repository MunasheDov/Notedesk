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
#include "app/note_ui.h"
#include "app/note_agent.h"
#ifndef _WIN32
#include "gen/icon_data.h"
#endif

enum {
    NOTE_CLI_MAX_ARGS     = 16,
    NOTE_CLI_ARENA_KB     = 16,
    NOTE_INDEX_STEP_MB    = 2,
    NOTE_BENCH_MSG_CAP    = 256,
    NOTE_BENCH_PREFIX_LEN = 16,
    NOTE_PROF_PREFIX_LEN  = 7,
    NOTE_IPC_PREFIX_LEN   = 12,
};

typedef struct {
    b32         show_help;
    b32         bench_startup;
    b32         agent_stdio;
    b32         agent_ipc;
    b32         no_agent_ipc;
    const char *bench_out;
    const char *prof_out;
    const char *agent_ipc_ep;
} NoteCliOpts;

static const f64 NOTE_INDEX_POLL_SEC       = 0.008;
static const f64 NOTE_AGENT_IPC_POLL_SEC   = 0.05;
static const f64 NOTE_UNDO_PRUNE_DELAY_SEC = 2.0;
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
    if (app->config_save_state == CFG_SAVE_DEBOUNCED && app->config_save_at > 0.0) {
        note_min_deadline(&next_t, app->config_save_at);
    }
    if (app->next_config_poll_t > 0.0) note_min_deadline(&next_t, app->next_config_poll_t);
    if (!app->undo_pruned && app->undo_prune_at_sec > 0.0) note_min_deadline(&next_t, app->undo_prune_at_sec);
    if (app->status_msg[0] && app->status_until_sec > 0.0) note_min_deadline(&next_t, app->status_until_sec);
    if (app->hover_tooltip.active && !app->hover_tooltip.visible_now &&
        app->hover_tooltip.hover_since_sec > 0.0) {
        note_min_deadline(&next_t, app->hover_tooltip.hover_since_sec + NOTE_TIP_DELAY_SEC);
    }
    note_min_deadline(&next_t, note_tab_hover_due_sec(app));
    note_min_deadline(&next_t, note_recent_hover_due_sec(app));
    if (app->font_preview_due_sec > 0.0) {
        note_min_deadline(&next_t, app->font_preview_due_sec);
    }
    if (app->agent_ipc_active && os_ipc_wait_fd(&app->agent_ipc) < 0) {
        note_min_deadline(&next_t, now + NOTE_AGENT_IPC_POLL_SEC);
    }

    if (focused && app->focus == FOCUS_EDITOR && app->tw.caret_blink_sec > 0.0) {
        f64 p = app->tw.caret_blink_sec;
        f64 el = (now >= app->caret_blink_epoch) ? (now - app->caret_blink_epoch) : 0.0;
        note_min_deadline(&next_t, app->caret_blink_epoch + (f64)((i64)(el / p) + 1) * p);
    }

    for (i32 i = 0; i < app->tab_count; ++i) {
        const NoteTab *t = &app->tabs[i];
        if (!t->doc.fully_indexed) note_min_deadline(&next_t, now + NOTE_INDEX_POLL_SEC);
        if (t->is_scratch && t->doc.dirty && (t->doc.total_bytes > 0 || t->scratch_has_file)) {
            note_min_deadline(&next_t, (t->scratch_dirty_since > 0.0 ? t->scratch_dirty_since : now) + app->tw.scratch_save_sec);
        }
        if (t->doc.undo_dirty) {
            note_min_deadline(&next_t, (t->doc.undo_dirty_since > 0.0 ? t->doc.undo_dirty_since : now) + app->tw.undo_flush_sec);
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
    const u8 *req_data = 0;
    isize req_len = 0;
    if (!os_ipc_poll_req_view(&app->agent_ipc, &req_data, &req_len) || req_len <= 0) return;
    if (!app->agent_ipc_enabled) {
        Str msg = STR("ERR IPC agent interface is disabled by user\nEND\n");
        (void)os_ipc_reply(&app->agent_ipc, msg.data, msg.len);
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
    os_mem_free(out_mem);
    *out_dirty = 1;
    if (quit) os_window_request_quit();
}

static void note_tick_background(NoteApp *app, f64 now, b32 *out_dirty) {
    PROF_BEGIN("note_bg_tick");
    app->last_time_sec = now;
    note_poll_agent_ipc(app, now, out_dirty);
    if (note_updater_poll(&app->updater)) *out_dirty = 1;

    b32 is_save = 0;
    i32 tab_idx = IDX_NONE;
    b32 accepted = 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *dlg_path = arena_push(scratch.arena, char, PATH_CAP);
    if (note_jobs_poll_dialog(&is_save, &tab_idx, &accepted, dlg_path, PATH_CAP)) {
        if (!is_save) {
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

    note_app_flush_scratches_and_undo(app, now, 0);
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
        (app->config_mtime_sec != prev_mtime || app->last_saved_cfg_hash != prev_hash)) {
        *out_dirty = 1;
    }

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

static void note_start_agent_ipc(NoteApp *app, const char *override_ep) {
    if (!app) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    char *ep = arena_push(scratch.arena, char, PATH_CAP);
    if (override_ep && override_ep[0]) {
        cstr_copy_cstr(ep, PATH_CAP, override_ep);
    } else {
#ifdef _WIN32
        cstr_copy_cstr(ep, PATH_CAP, "\\\\.\\pipe\\notedesk_agent");
#else
        if (app->cache_dir[0]) {
            os_fs_mkdir_p(app->cache_dir);
            isize n = cstr_fmt(ep, PATH_CAP, "%s/agent.sock", app->cache_dir);
            if (n <= 0 || n >= PATH_CAP) cstr_copy_cstr(ep, PATH_CAP, "/tmp/notedesk_agent.sock");
        } else {
            cstr_copy_cstr(ep, PATH_CAP, "/tmp/notedesk_agent.sock");
        }
#endif
    }
    if (os_ipc_listen(&app->agent_ipc, ep)) {
        app->agent_ipc_active = 1;
    }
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
            os_window_set_extra_wait_fd(os_ipc_wait_fd(&app->agent_ipc));
        }
        return;
    }

    if (app->agent_ipc_active && !prev_en && !os_ipc_is_alive(&app->agent_ipc)) {
        os_window_set_extra_wait_fd(IDX_NONE);
        os_ipc_close(&app->agent_ipc);
        app->agent_ipc_active = 0;
    }
    if (!app->agent_ipc_active && (!io_start_failed || !*io_start_failed)) {
        note_start_agent_ipc(app, opts ? opts->agent_ipc_ep : 0);
        if (!app->agent_ipc_active && io_start_failed) *io_start_failed = 1;
    }
    if (app->agent_ipc_active) {
        os_window_set_extra_wait_fd(os_ipc_wait_fd(&app->agent_ipc));
    }
}

static i32 note_run_app(const NoteCliOpts *opts) {
    if (opts && opts->show_help) {
        Str help = note_agent_usage_text();
        (void)os_stdio_write(help.data, help.len);
        return 0;
    }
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
        ArenaTemp ascr = scratch_begin(0, 0);
        char *aexe = arena_push(ascr.arena, char, PATH_CAP);
        os_get_app_dir(OS_DIR_EXE, "notedesk", aexe, PATH_CAP);
        os_font_init(aexe);
        scratch_end(ascr);
        (void)os_font_set_mono_family(app->editor_font);
        (void)os_font_set_code_family(app->code_font);
        os_font_set_render_mode(app->font_render_mode);
        note_open_cli_files(app);
        i32 rc = note_agent_run_stdio(app);
        note_app_flush_scratches_and_undo(app, os_now_sec(), 1);
        if (app->config_save_state != CFG_SAVE_CLEAN) {
            note_app_save_config(app);
            app->config_save_state = CFG_SAVE_CLEAN;
        }
        note_app_shutdown(app);
        os_font_shutdown();
        os_mem_free(app);
        os_scratch_release();
        prof_shutdown();
        return rc;
    }

    i32 init_w = (app->saved_win.w > 0) ? app->saved_win.w : app->tw.default_win_w;
    i32 init_h = (app->saved_win.h > 0) ? app->saved_win.h : app->tw.default_win_h;
    os_window_set_initial_placement(&app->saved_win);
    os_window_set_custom_chrome(1);
    if (!os_window_init(init_w, init_h, "NoteDesk")) {
        note_app_shutdown(app);
        os_mem_free(app);
        os_scratch_release();
        prof_shutdown();
        return 1;
    }
    u64 t_win = os_now_ns();

    f32 dpi = os_detect_dpi_scale();
    if (dpi > 0.0f) app->dpi_scale = dpi;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *exe_dir = arena_push(scratch.arena, char, PATH_CAP);
    os_get_app_dir(OS_DIR_EXE, "notedesk", exe_dir, PATH_CAP);
    os_font_init(exe_dir);
    scratch_end(scratch);
    (void)os_font_set_mono_family(app->editor_font);
    (void)os_font_set_code_family(app->code_font);
    os_font_set_render_mode(app->font_render_mode);
    u64 t_font = os_now_ns();

    note_open_cli_files(app);
    note_app_sync_window_title(app);

    if (opts && opts->agent_ipc && !opts->no_agent_ipc) app->agent_ipc_enabled = 1;
    b32 ipc_prev_enabled = app->agent_ipc_enabled ? 1 : 0;
    b32 ipc_start_failed = 0;

    i32 fb_w = 0;
    i32 fb_h = 0;
    u32 *pixels = os_window_pixels(&fb_w, &fb_h);
    OS_Input inp = { .win_w = fb_w, .win_h = fb_h, .focused = 1, .visible = 1,
                     .mouse_in_window = 1, .refresh_hz = OS_HZ_DEFAULT };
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
        os_window_present();
        PROF_END();
        t_pres = os_now_ns();
        loop.initialized = 1;
        loop.last_present_t = now0;
        os_loop_snap(&loop, &inp);
    } else {
        t_ren = os_now_ns();
        t_pres = t_ren;
        loop.dirty = 1;
    }
    if (bench_startup) os_window_request_quit();

    while (!os_window_should_close()) {
        if (!app->deferred_init_done) {
            app->deferred_init_done = 1;
            os_window_prewarm();
            inp.refresh_hz = os_window_refresh_hz();
#ifndef _WIN32
            os_set_window_icon(kNoteWindowIcons, countof(kNoteWindowIcons));
#endif
            OS_FontRenderMode prev_eff = os_font_effective_render_mode();
            i32 prev_ppi = os_font_screen_info().ppi;
            os_font_refresh_screen_info();
            if (os_font_effective_render_mode() != prev_eff ||
                os_font_screen_info().ppi != prev_ppi) {
                loop.dirty = 1;
            }
            if ((app->cache_dir[0] || app->scratch_dir[0]) && !app->undo_pruned) {
                app->undo_prune_at_sec = os_now_sec() + NOTE_UNDO_PRUNE_DELAY_SEC;
            }
            note_sync_agent_ipc(app, opts, &ipc_prev_enabled, &ipc_start_failed);
        }
        note_sync_agent_ipc(app, opts, &ipc_prev_enabled, &ipc_start_failed);
        f64 now = 0.0;
        f64 next_timer = note_next_timer_deadline(app, inp.focused, os_now_sec());
        b32 woke = note_jobs_take_wakeup();
        OS_Loop prev_loop = loop;
        OS_StepAction act = os_loop_step(&loop, &loop_cfg, &inp, woke, next_timer, &now);
        if (os_window_should_close()) break;
        if (app->agent_ipc_active) {
            b32 ipc_dirty = 0;
            note_poll_agent_ipc(app, now, &ipc_dirty);
            if (os_window_should_close()) break;
            if (ipc_dirty) {
                loop.dirty = 1;
                if (act != OS_STEP_RENDER) loop.immediate = 1;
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
                    if (app->present_rect_count > 0) {
                        os_window_present_rects(app->present_rects, app->present_rect_count);
                    } else {
                        os_window_present();
                    }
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

    u64 t_cl0 = os_now_ns();
    OS_WindowPlacement final_wp = {0};
    b32 got_wp = os_window_get_placement(&final_wp);
    os_window_hide();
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
        os_window_set_extra_wait_fd(IDX_NONE);
        os_ipc_close(&app->agent_ipc);
        app->agent_ipc_active = 0;
    }
    prof_shutdown();

    char bench_path[PATH_CAP];
    bench_path[0] = 0;
    if (bench_startup) {
        if (bench_out && bench_out[0]) {
            cstr_copy_cstr(bench_path, PATH_CAP, bench_out);
        } else if (app->cache_dir[0]) {
            isize blen = cstr_fmt(bench_path, PATH_CAP, "%s/bench_startup.txt", app->cache_dir);
            if (blen <= 0 || blen >= PATH_CAP) bench_path[0] = 0;
        } else {
            cstr_copy_cstr(bench_path, PATH_CAP, "bench_startup.txt");
        }
        if (!bench_out && app->cache_dir[0]) os_fs_mkdir_p(app->cache_dir);
    }

#if !defined(__SANITIZE_ADDRESS__) && !defined(NOTE_CLEAN_SHUTDOWN)
    if (bench_startup) note_write_bench(bench_path, t0, t_app, t_win, t_font, t_ren, t_pres, t_cl0, os_now_ns());
    os_fast_exit(0);
#else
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

static void note_parse_cli_arg(NoteCliOpts *opts, const char *arg) {
    if (!opts || !arg || !arg[0]) return;
    if (cstr_eq(arg, "-h") || cstr_eq(arg, "--help") || cstr_eq(arg, "--usage")) {
        opts->show_help = 1;
    } else if (cstr_eq(arg, "--bench-startup")) {
        opts->bench_startup = 1;
    } else if (cstr_starts_with(arg, "--bench-startup=")) {
        opts->bench_startup = 1;
        opts->bench_out = arg + NOTE_BENCH_PREFIX_LEN;
    } else if (cstr_starts_with(arg, "--prof=")) {
        opts->prof_out = arg + NOTE_PROF_PREFIX_LEN;
    } else if (cstr_eq(arg, "--agent")) {
        opts->agent_stdio = 1;
    } else if (cstr_eq(arg, "--agent-ipc")) {
        opts->agent_ipc = 1;
    } else if (cstr_starts_with(arg, "--agent-ipc=")) {
        opts->agent_ipc = 1;
        opts->agent_ipc_ep = arg + NOTE_IPC_PREFIX_LEN;
    } else if (cstr_eq(arg, "--no-agent-ipc")) {
        opts->no_agent_ipc = 1;
    }
}

#ifdef _WIN32
void __stdcall ExitProcess(u32 exit_code);
void WinMainCRTStartup(void) {
    Arena cli_a = arena_create(KB(NOTE_CLI_ARENA_KB));
    Str *args = arena_push(&cli_a, Str, NOTE_CLI_MAX_ARGS);
    isize argc = os_get_cli_args(&cli_a, args, NOTE_CLI_MAX_ARGS);
    NoteCliOpts opts = {0};
    for (isize i = 0; i < argc; ++i) {
        note_parse_cli_arg(&opts, str_to_cstr(&cli_a, args[i]));
    }
    i32 rc = note_run_app(&opts);
    arena_destroy(&cli_a);
    ExitProcess((u32)rc);
}
#else
int main(int argc, char **argv) {
    NoteCliOpts opts = {0};
    for (i32 i = 1; i < argc; ++i) {
        note_parse_cli_arg(&opts, argv[i]);
    }
    return (int)note_run_app(&opts);
}
#endif
