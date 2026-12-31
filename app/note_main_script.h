#pragma once

/*
 * app/note_main_script.h — Headless Offscreen `.ndscript` Runner for `notedesk --script <file>` (Pure C11).
 */

#include "app/note_script.h"

enum {
    NOTE_SCR_DEF_W       = 1280,
    NOTE_SCR_DEF_H       = 720,
    NOTE_SCR_MSG_CAP     = 512,
};

typedef struct {
    NoteApp *app;
    u32     *fb;
    i32      w;
    i32      h;
} NoteHeadlessScriptCtx;

static b32 note_hscr_resize(void *ctx, i32 w, i32 h, f32 zoom, f32 dpi) {
    NoteHeadlessScriptCtx *hc = (NoteHeadlessScriptCtx *)ctx;
    if (!hc || w <= 0 || h <= 0) return 0;
    if (w != hc->w || h != hc->h || !hc->fb) {
        u32 *nfb = (u32 *)os_mem_calloc((usize)w * (usize)h, sizeof(u32));
        if (!nfb) return 0;
        os_mem_free(hc->fb);
        hc->fb = nfb;
        hc->w = w;
        hc->h = h;
    }
    if (hc->app) {
        if (zoom > 0.0f) hc->app->zoom = zoom;
        if (dpi > 0.0f) hc->app->dpi_scale = dpi;
        hc->app->fast_paint.valid = 0;
        hc->app->pop_fast_paint.valid = 0;
    }
    return 1;
}

static void note_hscr_step(void *ctx, NoteApp *app, OS_Input *inp, f64 dt_sec) {
    NoteHeadlessScriptCtx *hc = (NoteHeadlessScriptCtx *)ctx;
    if (!hc || !hc->fb || !app || !inp) return;
    inp->win_w = hc->w;
    inp->win_h = hc->h;
    inp->focused = 1;
    inp->visible = 1;
    inp->refresh_hz = OS_HZ_DEFAULT;
    SwCanvas c = {0};
    canvas_init(&c, hc->fb, hc->w, hc->h);
    c.img_cache = app->img_scale_cache;
    f64 t = app->last_time_sec + ((dt_sec > 0.0) ? dt_sec : NS_DEF_DT_SEC);
    (void)note_app_update_and_render(app, inp, &c, t);
    inp->key_count = 0;
    inp->text_len = 0;
    inp->scroll_x = 0.0f;
    inp->scroll_y = 0.0f;
    inp->exposed = 0;
    for (i32 i = 0; i < OS_MBTN_COUNT; ++i) {
        inp->btn_pressed[i] = 0;
        inp->btn_released[i] = 0;
    }
}

static b32 note_hscr_snap(void *ctx, NoteApp *app, const char *path, const Rect *crop) {
    NoteHeadlessScriptCtx *hc = (NoteHeadlessScriptCtx *)ctx;
    if (!hc || !hc->fb || !app || !path || !path[0]) return 0;
    i32 ow = 0;
    i32 oh = 0;
    isize ob = 0;
    return note_app_save_frame_png_rect(app, hc->fb, hc->w, hc->h, crop, path, &ow, &oh, &ob);
}

static b32 note_hscr_find_widget(void *ctx, Str label, Rect *out_rect) {
    NoteHeadlessScriptCtx *hc = (NoteHeadlessScriptCtx *)ctx;
    if (!hc || !hc->app || !out_rect) return 0;
    const ChromeAnchors *a = &hc->app->anchors;
    Rect r = {0};
    if (str_eq_nocase(label, STR("Settings"))) r = a->settings_btn;
    else if (str_eq_nocase(label, STR("Tools"))) r = a->tools_btn;
    else if (str_eq_nocase(label, STR("Recent"))) r = a->recent_btn;
    else if (str_eq_nocase(label, STR("File"))) r = a->menu_file_btn;
    else if (str_eq_nocase(label, STR("Edit"))) r = a->menu_edit_btn;
    else if (str_eq_nocase(label, STR("View"))) r = a->menu_view_btn;
    else if (str_eq_nocase(label, STR("Help"))) r = a->menu_help_btn;
    else if (str_eq_nocase(label, STR("Editor"))) r = a->editor_rect;
    if (r.w <= 0 || r.h <= 0) return 0;
    *out_rect = r;
    return 1;
}

static i32 note_run_script_headless(NoteApp *app, const char *script_path) {
    if (!app || !script_path || !script_path[0]) return 1;
    NoteHeadlessScriptCtx hc = {0};
    hc.app = app;
    if (!note_hscr_resize(&hc, NOTE_SCR_DEF_W, NOTE_SCR_DEF_H, 1.0f, 1.0f)) return 1;

    NoteScriptHost host = {0};
    host.ctx = &hc;
    host.step_frame = note_hscr_step;
    host.resize_viewport = note_hscr_resize;
    host.find_widget = note_hscr_find_widget;
    host.snap_png = note_hscr_snap;

    NoteScriptState *st = (NoteScriptState *)os_mem_calloc(1, sizeof(NoteScriptState));
    if (!st) {
        os_mem_free(hc.fb);
        return 1;
    }
    b32 ok = note_script_load(st, script_path, &host);
    if (ok) ok = note_script_run_all(st, app);

    ArenaTemp scratch = scratch_begin(0, 0);
    char *msg = arena_push(scratch.arena, char, NOTE_SCR_MSG_CAP);
    if (msg) {
        isize n = ok
            ? cstr_fmt(msg, NOTE_SCR_MSG_CAP, "SCRIPT PASS %s (cmds=%d)\n", script_path, st->cmds_run)
            : cstr_fmt(msg, NOTE_SCR_MSG_CAP, "SCRIPT FAIL %s\n", st->err[0] ? st->err : script_path);
        if (n > 0) (void)os_stdio_write((const u8 *)msg, n);
    }
    scratch_end(scratch);
    note_script_free(st);
    os_mem_free(st);
    os_mem_free(hc.fb);
    return ok ? 0 : 1;
}
