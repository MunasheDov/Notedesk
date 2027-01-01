/* NoteDesk Headless Widget-Tree & G-Buffer UI Verifier CLI (Pure C11, Zero X11). */
#define _POSIX_C_SOURCE 200809L
#define BASE_UI_VERIFY 1
#define BASE_UI_VERIFY_IMPLEMENTATION

#include "base/base.h"
#include "app/note_ui.h"
#include "app/note_jobs.h"
#include "app/verify_ui_mocks.h"
#include "app/note_script.h"

#include <dirent.h>
#include <errno.h>
#include <poll.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static i32 g_vui_out_fd = 1;
static i32 g_vui_err_fd = 2;

static void vui_write(b32 is_err, const char *s, isize n) {
    if (n <= 0) return;
    i32 fd = is_err ? g_vui_err_fd : g_vui_out_fd;
    isize off = 0;
    while (off < n) {
        isize r = write(fd, s + off, (usize)(n - off));
        if (r <= 0) {
            if (r < 0 && errno == EINTR) continue;
            break;
        }
        off += r;
    }
}

static void vui_printf(b32 is_err, const char *fmt, ...) BASE_PRINTF(2, 3);
static void vui_printf(b32 is_err, const char *fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    isize n = cstr_vfmt(buf, (isize)sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) vui_write(is_err, buf, isize_min(n, (isize)sizeof(buf) - 1));
}

static void vui_rm_rf(const char *path) {
    if (!path || !str_starts_with(str_from_cstr(path), STR("/tmp/notedesk_vui_"))) return;
    struct stat st;
    if (lstat(path, &st) != 0) return;
    if (!S_ISDIR(st.st_mode)) {
        (void)unlink(path);
        return;
    }
    DIR *d = opendir(path);
    if (d) {
        struct dirent *e = 0;
        while ((e = readdir(d)) != 0) {
            if (cstr_eq(e->d_name, ".") || cstr_eq(e->d_name, "..")) continue;
            char child[PATH_CAP];
            cstr_fmt(child, (isize)sizeof(child), "%s/%s", path, e->d_name);
            vui_rm_rf(child);
        }
        closedir(d);
    }
    (void)rmdir(path);
}

/* ---- Session, Fixtures & Frame Stepping ---- */

typedef struct {
    NoteApp    *app;
    UiVerify   *verify;
    u32        *fb;
    i32         fb_cap;
    i32         w;
    i32         h;
    OS_Input    inp;
    f64         now_sec;
    b32         dump_tree;
    const char *dump_on_fail_dir;
    i32         scenarios_run;
    i32         failed_scenarios;
    b32         dumped_fail;
} VuiSession;

static void vui_ensure_fb(VuiSession *s, i32 w, i32 h) {
    w = i32_clamp(320, w, 3840);
    h = i32_clamp(240, h, 2160);
    i32 need = w * h;
    if (need > s->fb_cap) {
        os_mem_free(s->fb);
        s->fb = (u32 *)os_mem_calloc((usize)need, sizeof(u32));
        s->fb_cap = s->fb ? need : 0;
    }
    s->w = w;
    s->h = h;
    s->inp.win_w = w;
    s->inp.win_h = h;
}

static void vui_seed_fixtures(NoteApp *app) {
    static const char kSampleC[] =
        "/* NoteDesk sample C11 unit */\n#include <stdint.h>\n"
        "typedef struct { int32_t x; int32_t y; const char *label; } NoteSampleNode;\n"
        "static int32_t compute_checksum(const char *s, int32_t len) {\n"
        "    int32_t acc = 0x1337;\n"
        "    for (int32_t i = 0; i < len; ++i) acc = (acc * 31) ^ (int32_t)(unsigned char)s[i];\n"
        "    return acc;\n}\n"
        "/* Long line to exercise horizontal scroll and word wrap across viewports: NoteDesk renders piece-table text smoothly with zero full-file copies. */\n"
        "int32_t run_demo(NoteSampleNode *node) {\n"
        "    if (!node || !node->label) return -1;\n"
        "    return compute_checksum(node->label, 12) + node->x + node->y;\n}\n"
        "\t// Tab comment with trailing spaces   \nconst char *kGreeting = \"Hello, NoteDesk!\";\n";
    static const char kSampleCjk[] =
        "# Multilingual CJK & UTF-8 Notes\n\n"
        "- JP: \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\xE3\x83\x86\xE3\x82\xAD\xE3\x82\xB9\xE3\x83\x88 (NoteDesk)\n"
        "- ZH: \xE4\xB8\xAD\xE6\x96\x87\xE7\xBC\x96\xE8\xBE\x91\xE5\x99\xA8\xE6\xB5\x8B\xE8\xAF\x95\n"
        "- KO: \xED\x95\x9C\xEA\xB5\xAD\xEC\x96\xB4 \xEB\xA9\x94\xEB\xAA\xA8\xEC\x9E\xA5 \xED\x85\x8C\xEC\x8A\xA4\xED\x8A\xB8\n";
    static const char kSampleScratch[] = "Scratch Pad TODO:\n  1. Verify word wrap\n  2. Check popover anchoring\n";

    app->theme_id = THEME_DARK;
    app->zoom = 1.0f;
    app->dpi_scale = 1.0f;
    app->editor_font_size = NOTE_FONT_SIZE_DEF;
    app->show_line_numbers = 1;
    app->word_wrap = 1;
    app->show_whitespace = 0;
    app->syntax_highlight = 1;
    app->scroll_smooth = 0;
    app->classic_menus = 1;
    app->distraction_free = 0;
    app->wide_margin = NOTE_MARGIN_OFF;

    while (app->tab_count > 1) note_app_close_tab(app, app->tab_count - 1, 1);
    NoteTab *t0 = &app->tabs[0];
    t0->is_scratch = 0;
    t0->missing_file = 0;
    cstr_copy_cstr(t0->path, (isize)sizeof(t0->path), "/tmp/notedesk_vui_demo/main.c");
    cstr_copy_cstr(t0->display_title, (isize)sizeof(t0->display_title), "main.c");
    doc_set_text_mem(&t0->doc, STR(kSampleC));
    t0->lang = SYN_LANG_C;
    t0->doc.dirty = 1;
    doc_move_cursor(&t0->doc, 110, 0);

    i32 idx1 = note_app_new_scratch_tab(app, 0);
    if (idx1 >= 0) {
        NoteTab *t1 = &app->tabs[idx1];
        t1->is_scratch = 0;
        cstr_copy_cstr(t1->path, (isize)sizeof(t1->path), "/tmp/notedesk_vui_demo/cjk_notes.txt");
        cstr_copy_cstr(t1->display_title, (isize)sizeof(t1->display_title), "cjk_notes.txt");
        doc_set_text_mem(&t1->doc, STR(kSampleCjk));
        t1->lang = SYN_LANG_PLAIN;
        t1->doc.dirty = 0;
    }

    i32 idx2 = note_app_new_scratch_tab(app, 0);
    if (idx2 >= 0) {
        NoteTab *t2 = &app->tabs[idx2];
        doc_set_text_mem(&t2->doc, STR(kSampleScratch));
        t2->doc.dirty = 0;
        note_app_refresh_tab_meta(app, t2);
    }
    app->active_tab = 0;
    app->recent_count = 0;
    note_app_record_recent(app, "/tmp/notedesk_vui_demo/scratch_001.txt", "Scratch Pad TODO", 1);
    note_app_record_recent(app, "/tmp/notedesk_vui_demo/notes_todo.md", "notes_todo.md", 0);
    note_app_record_recent(app, "/tmp/notedesk_vui_demo/main.c", "main.c", 0);

    mem_zero(&app->updater, sizeof(app->updater));
    app->updater.stage = UPD_STAGE_AVAILABLE;
    cstr_copy_cstr(app->updater.available_version, (isize)sizeof(app->updater.available_version), "0.2.0");
    cstr_copy_cstr(app->updater.download_url, (isize)sizeof(app->updater.download_url),
                   "https://example.invalid/notedesk-0.2.0-linux-x64");
    app->updater.expected_size = 248 * 1024;
    cstr_copy_cstr(app->updater.changelog, (isize)sizeof(app->updater.changelog),
                   "## 0.2.0\n- Headless G-buffer UI verifier\n- CJK word wrap polish\n");
}

static i32 vui_step_frame_dt(VuiSession *s, const char *label, f64 dt_sec) {
    vui_ensure_fb(s, s->w, s->h);
    s->now_sec += dt_sec;
    s->inp.focused = 1;
    s->inp.visible = 1;
    s->inp.mouse_in_window = 1;

    SwCanvas cv = {0};
    canvas_init(&cv, s->fb, s->w, s->h);
    cv.verify = s->verify;

    if (!ui_verify_begin_frame(s->verify, s->w, s->h, s->inp.mouse_x, s->inp.mouse_y, 1)) {
        vui_printf(1, "ERR ui_verify_begin_frame failed (%dx%d)\n", s->w, s->h);
        return 1;
    }
    (void)note_app_update_and_render(s->app, &s->inp, &cv, s->now_sec);
    i32 viols = ui_verify_end_frame(s->verify);

    for (i32 i = 0; i < (i32)OS_MBTN_COUNT; ++i) {
        s->inp.btn_pressed[i] = 0;
        s->inp.btn_released[i] = 0;
    }
    s->inp.scroll_y = 0.0f;
    s->inp.scroll_x = 0.0f;
    s->inp.key_count = 0;
    s->inp.text_len = 0;

    if (viols > 0) {
        for (i32 i = 0; i < s->verify->violation_count; ++i) {
            char line[512];
            isize n = ui_verify_format_violation(&s->verify->violations[i], line, (isize)sizeof(line));
            vui_write(1, line, n);
        }
        if (s->dump_on_fail_dir && !s->dumped_fail) {
            char pfx[96];
            cstr_fmt(pfx, (isize)sizeof(pfx), "fail_%s_f%d", label ? label : "run", s->verify->frames_checked);
            ui_verify_dump_debug_bundle(s->verify, s->fb, s->dump_on_fail_dir, pfx);
            vui_printf(1, "DUMPED_FAIL dir=%s prefix=%s\n", s->dump_on_fail_dir, pfx);
            s->dumped_fail = 1;
        }
    }
    return viols;
}

static i32 vui_step_frame(VuiSession *s, const char *label) {
    return vui_step_frame_dt(s, label, 0.016);
}

static void vui_dump_tree_stdout(const VuiSession *s) {
    isize cap = KB(256);
    char *buf = (char *)os_mem_alloc((usize)cap);
    if (!buf) return;
    isize n = ui_verify_dump_tree(s->verify, buf, cap);
    vui_write(0, buf, n);
    os_mem_free(buf);
}

static void vui_reset_app(VuiSession *s, i32 w, i32 h, f32 zoom) {
    if (s->app) {
        note_app_shutdown(s->app);
        os_mem_free(s->app);
    }
    g_vui_should_close = 0;
    g_vui_maximized = 0;
    g_vui_fullscreen = 0;
    g_vui_dpi_scale = 1.0f;
    s->app = (NoteApp *)os_mem_calloc(1, sizeof(NoteApp));
    note_app_init(s->app);
    vui_seed_fixtures(s->app);
    s->app->zoom = zoom;
    mem_zero(&s->inp, sizeof(s->inp));
    s->inp.mouse_x = -1;
    s->inp.mouse_y = -1;
    s->now_sec = 1.0;
    s->dumped_fail = 0;
    vui_ensure_fb(s, w, h);
}

/* ---- Unified `.ndscript` Host Bridge ---- */

typedef struct {
    VuiSession *s;
    const char *label;
    i32         viols;
} VuiScriptCtx;

static void vui_script_step_cb(void *ctx, NoteApp *app, OS_Input *inp, f64 dt_sec) {
    VuiScriptCtx *sc = (VuiScriptCtx *)ctx;
    (void)app;
    sc->s->inp = *inp;
    sc->s->inp.win_w = sc->s->w;
    sc->s->inp.win_h = sc->s->h;
    sc->viols += vui_step_frame_dt(sc->s, sc->label, dt_sec);
}

static b32 vui_script_resize_cb(void *ctx, i32 w, i32 h, f32 zoom, f32 dpi) {
    VuiScriptCtx *sc = (VuiScriptCtx *)ctx;
    g_vui_dpi_scale = dpi;
    sc->s->app->zoom = zoom;
    sc->s->app->dpi_scale = dpi;
    vui_ensure_fb(sc->s, w, h);
    return 1;
}

static b32 vui_script_find_widget_cb(void *ctx, Str label_or_id, Rect *out_rect) {
    VuiScriptCtx *sc = (VuiScriptCtx *)ctx;
    const UiVerify *v = sc->s->verify;
    if (v && label_or_id.len > 0) {
        for (i32 i = v->node_count; i >= 1; --i) {
            const UiWidgetNode *nd = &v->nodes[i];
            if (nd->clipped_rect.w <= 0 || nd->clipped_rect.h <= 0) continue;
            Str id_s = str_from_cstr(nd->id);
            Cut parts = str_cut(id_s, ':');
            if (str_eq_nocase(id_s, label_or_id) ||
                (parts.ok && str_eq_nocase(parts.tail, label_or_id))) {
                if (out_rect) *out_rect = rect_make(nd->clipped_rect.x, nd->clipped_rect.y,
                                                    nd->clipped_rect.w, nd->clipped_rect.h);
                return 1;
            }
        }
    }
    UiVRect vr = {0};
    if (!ui_verify_find_widget(v, label_or_id, 0, 0, &vr)) return 0;
    if (out_rect) *out_rect = rect_make(vr.x, vr.y, vr.w, vr.h);
    return 1;
}

static b32 vui_script_snap_cb(void *ctx, NoteApp *app, const char *path, const Rect *crop) {
    VuiScriptCtx *sc = (VuiScriptCtx *)ctx;
    return note_app_save_frame_png_rect(app, sc->s->fb, sc->s->w, sc->s->h, crop, path, 0, 0, 0);
}

static i32 vui_run_script(VuiSession *s, const char *path) {
    s->scenarios_run++;
    vui_reset_app(s, 1280, 720, 1.0f);
    s->now_sec = os_now_sec();

    const char *base = cstr_find_last_char(path, '/');
    base = base ? (base + 1) : path;
    VuiScriptCtx sc = { .s = s, .label = base, .viols = 0 };
    NoteScriptHost host = {
        .ctx = &sc,
        .step_frame = vui_script_step_cb,
        .resize_viewport = vui_script_resize_cb,
        .find_widget = vui_script_find_widget_cb,
        .snap_png = vui_script_snap_cb,
    };

    NoteScriptState *st = (NoteScriptState *)os_mem_calloc(1, sizeof(NoteScriptState));
    if (!st) {
        s->failed_scenarios++;
        return 1;
    }
    b32 ok = note_script_load(st, path, &host);
    if (ok) ok = note_script_run_all(st, s->app);
    if (s->dump_tree) vui_dump_tree_stdout(s);

    i32 viols = sc.viols;
    if (!ok) {
        vui_printf(1, "SCRIPT_FAIL %s\n", st->err);
        viols++;
    }
    if (viols > 0) {
        s->failed_scenarios++;
        vui_printf(1, "SCENARIO_FAIL name=%s viewport=%dx%d zoom=%.2f violations=%d\n",
                   path, s->w, s->h, (f64)s->app->zoom, viols);
    }
    note_script_free(st);
    os_mem_free(st);
    return viols;
}

#include "app/verify_ui_extra.h"
#include "app/verify_ui_w15.h"
#include "app/verify_ui_w19.h"

/* ---- Built-In Scenarios ---- */

static i32 vui_run_scenario(VuiSession *s, const char *name, i32 w, i32 h, f32 zoom) {
    s->scenarios_run++;
    vui_reset_app(s, w, h, zoom);
    NoteApp *app = s->app;
    i32 viols = 0;

    if (cstr_eq(name, "dark_editor")) {
        app->theme_id = THEME_DARK;
        viols += vui_step_frame(s, name);
        if (app->anchors.tabs_rect.w <= 0 || app->anchors.toolbar_rect.w <= 0 ||
            app->anchors.status_rect.w <= 0 || app->anchors.editor_rect.w <= 0) viols++;
        app->active_tab = 1;
        viols += vui_step_frame(s, name);
        app->active_tab = 2;
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "light_editor")) {
        app->theme_id = THEME_LIGHT;
        app->show_whitespace = 1;
        app->word_wrap = 0;
        NoteTab *t = note_app_active_tab(app);
        if (t) {
            doc_move_cursor(&t->doc, 75, 0);
            doc_move_cursor(&t->doc, 185, 1);
        }
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "no_gutter_wrap")) {
        app->show_line_numbers = 0;
        app->show_whitespace = 1;
        app->editor_font_size = 22;
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "find_replace")) {
        viols += vui_step_frame(s, name);
        note_app_open_find(app, 1);
        textbox_set(&app->find_box, STR("int32_t"));
        textbox_set(&app->replace_box, STR("i32"));
        app->find_query_hash = 0;
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "goto_line")) {
        viols += vui_step_frame(s, name);
        note_app_open_goto(app);
        textbox_set(&app->goto_box, STR("12"));
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "settings_theme") || cstr_eq(name, "settings_font")) {
        b32 is_font = cstr_eq(name, "settings_font");
        viols += vui_step_frame(s, name);
        note_app_toggle_popover(app, POP_SETTINGS);
        app->settings_sub_open = is_font ? SETTINGS_SUB_FONT : SETTINGS_SUB_THEME;
        if (is_font) {
            note_app_ensure_font_families(app);
            textbox_set(&app->font_search_box, STR("Mono"));
            app->focus = FOCUS_FONT_SEARCH;
        }
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "updater") || cstr_eq(name, "confirm_close")) {
        viols += vui_step_frame(s, name);
        if (cstr_eq(name, "updater")) {
            note_app_toggle_popover(app, POP_UPDATER);
            app->updater_source_open = 1;
        } else {
            app->popover = POP_CONFIRM_CLOSE;
            app->confirm_close_tab = tab_h_from_idx0(0);
        }
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "ime_preedit")) {
        viols += vui_step_frame(s, name);
        Str pre = STR("にほんご変換");
        mem_copy(s->inp.ime_preedit, pre.data, (usize)pre.len);
        s->inp.ime_len = pre.len;
        s->inp.ime_cursor = pre.len;
        s->inp.ime_target_end = 12;
        s->inp.ime_active = 1;
        s->inp.ime_changed = 1;
        viols += vui_step_frame(s, name);
        note_app_open_find(app, 1);
        textbox_set(&app->find_box, STR("main"));
        s->inp.ime_changed = 1;
        viols += vui_step_frame(s, name);
        s->inp.ime_active = 0;
        s->inp.ime_len = 0;
        s->inp.ime_changed = 1;
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "classic_menus_and_autofold")) {
        viols += vui_scen_classic_menus_and_autofold(s, name, w);
    } else {
        static const struct { const char *name; NotePopoverKind kind; } kSimplePops[] = {
            { "settings", POP_SETTINGS }, { "tools", POP_TOOLS }, { "recent", POP_RECENT },
            { "lang", POP_LANG }, { "eol", POP_EOL },
        };
        b32 matched = 0;
        for (isize k = 0; k < countof(kSimplePops); ++k) {
            if (cstr_eq(name, kSimplePops[k].name)) {
                viols += vui_step_frame(s, name);
                note_app_toggle_popover(app, kSimplePops[k].kind);
                viols += vui_step_frame(s, name);
                matched = 1;
                break;
            }
        }
        if (!matched) {
            const char *alias = cstr_eq(name, "md_wrap_click_hscroll_and_overlays")
                                    ? "md_click_hscroll_and_overlays" : name;
            viols += vui_run_extra_scenario(s, alias, &matched);
            if (!matched) viols += vui_run_w15_scenario(s, alias, &matched);
            if (!matched) viols += vui_run_w19_scenario(s, alias, &matched);
        }
        if (!matched) {
            vui_printf(1, "ERR unknown scenario '%s' (try --list-scenarios)\n", name);
            s->failed_scenarios++;
            return 1;
        }
    }

    if (s->dump_tree) vui_dump_tree_stdout(s);
    if (viols > 0) {
        s->failed_scenarios++;
        vui_printf(1, "SCENARIO_FAIL name=%s viewport=%dx%d zoom=%.2f violations=%d\n",
                   name, w, h, (f64)zoom, viols);
    }
    return viols;
}

/* ---- Scenario Registry, Script Discovery & Fork Parallel Worker Pool ---- */

typedef struct {
    const char *name;
    i32         w;
    i32         h;
    f32         zoom;
} VuiScenSpec;

typedef struct {
    b32  is_script;
    char name[PATH_CAP];
    i32  w;
    i32  h;
    f32  zoom;
} VuiJob;

typedef struct {
    i32 scenarios_run;
    i32 failed_scenarios;
    i32 frames_checked;
    i32 total_widgets;
    i32 max_overdraw;
    i32 total_violations;
    i32 rc_viols;
    b32 fuzz_ran;
    b32 fuzz_passed;
    i32 fuzz_hits;
    i32 fuzz_max_od;
} VuiWorkerResult;

static const VuiScenSpec kAllScenarios[] = {
    { "dark_editor",                          1280, 720,  1.0f },
    { "light_editor",                         1280, 720,  1.0f },
    { "no_gutter_wrap",                       1280, 720,  1.0f },
    { "find_replace",                         1280, 720,  1.0f },
    { "goto_line",                            1280, 720,  1.0f },
    { "settings",                             1280, 720,  1.0f },
    { "settings_theme",                       1280, 720,  1.0f },
    { "settings_font",                        1280, 720,  1.0f },
    { "tools",                                1280, 720,  1.0f },
    { "recent",                               1280, 720,  1.0f },
    { "lang",                                 1280, 720,  1.0f },
    { "eol",                                  1280, 720,  1.0f },
    { "updater",                              1280, 720,  1.0f },
    { "confirm_close",                        1280, 720,  1.0f },
    { "wide_margin_ultrawide",                2560, 1080, 1.0f },
    { "hidpi_2x",                             2560, 1440, 1.0f },
    { "distraction_free",                     1280, 720,  1.0f },
    { "settings_margin_pin",                  1280, 720,  1.0f },
    { "binary_file",                          1280, 720,  1.0f },
    { "fitts_scroll_find_caret",              1280, 720,  1.0f },
    { "polish_popovers_and_hscroll",          1280, 720,  1.0f },
    { "command_palette_and_drop",             1280, 720,  1.0f },
    { "markdown_raw_and_wysiwyg",             1280, 720,  1.0f },
    { "previews_and_click_open",              1280, 720,  1.0f },
    { "visual_nav_and_scroll_clamp",          1280, 720,  1.0f },
    { "md_codeblock_images_and_checkbox",     1280, 720,  1.0f },
    { "drag_text_and_keep_in_view",           1280, 720,  1.0f },
    { "md_click_hscroll_and_overlays",        1280, 720,  1.0f },
    { "ime_preedit",                          1280, 720,  1.0f },
    { "classic_menus_and_autofold",           1280, 720,  1.0f },
    { "tufte_margin_inlays_ultrawide",        1920, 1080, 1.0f },
    { "inlays_narrow_inline_and_badge",       900,  700,  1.0f },
    { "dirty_tab_dot_all_themes",             1280, 720,  1.0f },
    { "keybindings_modal_normal_and_conflict", 1280, 720, 1.0f },
    { "csv_table_wysiwyg_and_sort",           1280, 720,  1.0f },
    { "spreadsheet_parity",                   1280, 720,  1.0f },
    { "spreadsheet_parity",                   800,  600,  1.0f },
    { "tsv_wide_hscroll_and_raw_rainbow",     900,  600,  1.0f },
    { "md_table_and_centered_image",          1280, 720,  1.0f },
    { "file_links_hover_and_ctrl_click",      1280, 720,  1.0f },
    { "odin_and_toml_views",                  1280, 720,  1.0f },
    { "wysiwyg_and_csv_highlights",           1280, 720,  1.0f },
    { "diff_split_unified_and_compare",       1280, 720,  1.0f },
    { "dirty_close_recent_and_author_ovl",    1280, 720,  1.0f },
    { "multisheet_split_and_json",            1280, 720,  1.0f },
    { "w10_w13_surfaces",                     1280, 720,  1.0f },
};

static const VuiScenSpec kExtraRuns[] = {
    { "dark_editor",                          800,  600,  1.0f },
    { "find_replace",                         800,  600,  1.0f },
    { "settings",                             800,  600,  1.0f },
    { "updater",                              800,  600,  1.0f },
    { "confirm_close",                        800,  600,  1.0f },
    { "command_palette_and_drop",             800,  600,  1.0f },
    { "markdown_raw_and_wysiwyg",             800,  600,  1.0f },
    { "diff_split_unified_and_compare",       800,  600,  1.0f },
    { "dirty_close_recent_and_author_ovl",    800,  600,  1.0f },
    { "keybindings_modal_normal_and_conflict", 800, 600,  1.0f },
    { "classic_menus_and_autofold",           540,  600,  1.0f },
    { "dark_editor",                          1920, 1080, 1.5f },
    { "light_editor",                         1920, 1080, 1.5f },
    { "settings",                             1920, 1080, 1.5f },
    { "updater",                              1920, 1080, 1.5f },
    { "markdown_raw_and_wysiwyg",             1920, 1080, 1.5f },
    { "multisheet_split_and_json",            1920, 1080, 1.0f },
    { "multisheet_split_and_json",            800,  600,  1.0f },
};

static b32 vui_matches_filter(const char *name, const char *filter) {
    if (!filter || !filter[0]) return 1;
    return str_contains_nocase(str_from_cstr(name), str_from_cstr(filter));
}

static void vui_push_job(VuiJob *jobs, i32 *cnt, i32 cap, b32 is_script,
                         const char *name, i32 w, i32 h, f32 zoom, const char *filter) {
    if (*cnt >= cap || !vui_matches_filter(name, filter)) return;
    VuiJob *j = &jobs[(*cnt)++];
    mem_zero(j, sizeof(*j));
    j->is_script = is_script;
    cstr_copy_cstr(j->name, (isize)sizeof(j->name), name);
    j->w = w;
    j->h = h;
    j->zoom = zoom;
}

static void vui_collect_scripts(const char *path, VuiJob *jobs, i32 *cnt, i32 cap, const char *filter) {
    struct stat st;
    if (!path || stat(path, &st) != 0) return;
    if (!S_ISDIR(st.st_mode)) {
        vui_push_job(jobs, cnt, cap, 1, path, 1280, 720, 1.0f, filter);
        return;
    }
    i32 start = *cnt;
    DIR *d = opendir(path);
    if (!d) return;
    struct dirent *e = 0;
    while ((e = readdir(d)) != 0) {
        Str nm = str_from_cstr(e->d_name);
        if (!str_ends_with_nocase(nm, STR(".ndscript"))) continue;
        char full[PATH_CAP];
        cstr_fmt(full, (isize)sizeof(full), "%s/%s", path, e->d_name);
        vui_push_job(jobs, cnt, cap, 1, full, 1280, 720, 1.0f, filter);
    }
    closedir(d);
    /* Insertion sort discovered scripts for deterministic order */
    for (i32 i = start + 1; i < *cnt; ++i) {
        VuiJob key = jobs[i];
        i32 j = i - 1;
        while (j >= start && cstr_cmp(jobs[j].name, key.name) > 0) {
            jobs[j + 1] = jobs[j];
            j--;
        }
        jobs[j + 1] = key;
    }
}

static void vui_run_worker_slice(const VuiJob *jobs, i32 n_jobs, i32 worker_id, i32 n_workers,
                                 i32 max_overdraw, b32 dump_tree, const char *dump_fail_dir,
                                 i32 fuzz_steps, u64 fuzz_seed, VuiWorkerResult *out) {
    mem_zero(out, sizeof(*out));
    VuiSession sess = {0};
    sess.verify = ui_verify_create();
    if (!sess.verify) {
        out->rc_viols = 1;
        return;
    }
    sess.verify->max_overdraw = max_overdraw;
    note_ui_verify_register_app(sess.verify);
    sess.dump_tree = dump_tree;
    sess.dump_on_fail_dir = dump_fail_dir;

    for (i32 i = worker_id; i < n_jobs; i += n_workers) {
        if (jobs[i].is_script) {
            out->rc_viols += vui_run_script(&sess, jobs[i].name);
        } else {
            out->rc_viols += vui_run_scenario(&sess, jobs[i].name, jobs[i].w, jobs[i].h, jobs[i].zoom);
        }
    }
    if (fuzz_steps > 0 && worker_id == 0) {
        i32 hits = 0;
        i32 fv = vui_run_fuzz(&sess, fuzz_steps, fuzz_seed, &hits);
        out->rc_viols += fv;
        out->fuzz_ran = 1;
        out->fuzz_passed = (fv == 0) ? 1 : 0;
        out->fuzz_hits = hits;
        out->fuzz_max_od = sess.verify->max_overdraw_seen;
    }

    out->scenarios_run = sess.scenarios_run;
    out->failed_scenarios = sess.failed_scenarios;
    out->frames_checked = sess.verify->frames_checked;
    out->total_widgets = sess.verify->total_widgets_seen;
    out->max_overdraw = sess.verify->max_overdraw_seen;
    out->total_violations = sess.verify->total_violations;

    if (sess.app) {
        note_app_shutdown(sess.app);
        os_mem_free(sess.app);
    }
    os_mem_free(sess.fb);
    ui_verify_destroy(sess.verify);
}

static void vui_merge_result(VuiWorkerResult *dst, const VuiWorkerResult *src) {
    dst->scenarios_run += src->scenarios_run;
    dst->failed_scenarios += src->failed_scenarios;
    dst->frames_checked += src->frames_checked;
    dst->total_widgets += src->total_widgets;
    if (src->max_overdraw > dst->max_overdraw) dst->max_overdraw = src->max_overdraw;
    dst->total_violations += src->total_violations;
    dst->rc_viols += src->rc_viols;
    if (src->fuzz_ran) {
        dst->fuzz_ran = 1;
        dst->fuzz_passed = src->fuzz_passed;
        dst->fuzz_hits = src->fuzz_hits;
        dst->fuzz_max_od = src->fuzz_max_od;
    }
}

static void vui_run_pool(const VuiJob *jobs, i32 n_jobs, i32 n_workers, i32 max_overdraw,
                         b32 dump_tree, const char *dump_fail_dir, i32 fuzz_steps, u64 fuzz_seed,
                         VuiWorkerResult *agg) {
    mem_zero(agg, sizeof(*agg));
    if (n_workers <= 1 || n_jobs <= 1) {
        vui_run_worker_slice(jobs, n_jobs, 0, 1, max_overdraw, dump_tree, dump_fail_dir,
                             fuzz_steps, fuzz_seed, agg);
        return;
    }
    enum { MAX_W = 8, LOG_INIT = 4096 };
    if (n_workers > MAX_W) n_workers = MAX_W;
    if (n_workers > n_jobs) n_workers = n_jobs;

    pid_t pids[MAX_W];
    i32 log_fds[MAX_W];
    i32 res_fds[MAX_W];
    char *logs[MAX_W];
    isize log_lens[MAX_W];
    isize log_caps[MAX_W];
    i32 open_logs = 0;

    for (i32 w = 0; w < n_workers; ++w) {
        pids[w] = -1;
        log_fds[w] = -1;
        res_fds[w] = -1;
        logs[w] = 0;
        log_lens[w] = 0;
        log_caps[w] = 0;
        int lp[2];
        int rp[2];
        if (pipe(lp) != 0 || pipe(rp) != 0) {
            agg->rc_viols++;
            continue;
        }
        pid_t pid = fork();
        if (pid == 0) {
            close(lp[0]);
            close(rp[0]);
            for (i32 p = 0; p < w; ++p) {
                if (log_fds[p] >= 0) close(log_fds[p]);
                if (res_fds[p] >= 0) close(res_fds[p]);
            }
            char c_cfg[128];
            char c_cache[128];
            cstr_fmt(c_cfg, (isize)sizeof(c_cfg), "/tmp/notedesk_vui_cfg_%d", (i32)getpid());
            cstr_fmt(c_cache, (isize)sizeof(c_cache), "/tmp/notedesk_vui_cache_%d", (i32)getpid());
            setenv("XDG_CONFIG_HOME", c_cfg, 1);
            setenv("XDG_CACHE_HOME", c_cache, 1);
            g_vui_out_fd = lp[1];
            g_vui_err_fd = lp[1];

            VuiWorkerResult wr;
            vui_run_worker_slice(jobs, n_jobs, w, n_workers, max_overdraw, dump_tree, dump_fail_dir,
                                 fuzz_steps, fuzz_seed, &wr);
            isize wn = write(rp[1], &wr, sizeof(wr));
            (void)wn;
            close(lp[1]);
            close(rp[1]);
            vui_rm_rf(c_cfg);
            vui_rm_rf(c_cache);
            _exit(0);
        }
        close(lp[1]);
        close(rp[1]);
        if (pid < 0) {
            close(lp[0]);
            close(rp[0]);
            agg->rc_viols++;
            continue;
        }
        pids[w] = pid;
        log_fds[w] = lp[0];
        res_fds[w] = rp[0];
        open_logs++;
    }

    while (open_logs > 0) {
        struct pollfd pfds[MAX_W];
        i32 map[MAX_W];
        i32 nf = 0;
        for (i32 w = 0; w < n_workers; ++w) {
            if (log_fds[w] < 0) continue;
            pfds[nf].fd = log_fds[w];
            pfds[nf].events = POLLIN;
            pfds[nf].revents = 0;
            map[nf++] = w;
        }
        if (nf == 0) break;
        if (poll(pfds, (nfds_t)nf, -1) < 0) {
            if (errno == EINTR) continue;
            break;
        }
        for (i32 k = 0; k < nf; ++k) {
            if (pfds[k].revents == 0) continue;
            i32 w = map[k];
            char tmp[2048];
            isize r = read(log_fds[w], tmp, sizeof(tmp));
            if (r > 0) {
                if (log_lens[w] + r > log_caps[w]) {
                    isize ncap = log_caps[w] ? log_caps[w] * 2 : LOG_INIT;
                    while (ncap < log_lens[w] + r) ncap *= 2;
                    char *nb = (char *)os_mem_realloc(logs[w], (usize)ncap);
                    if (nb) {
                        logs[w] = nb;
                        log_caps[w] = ncap;
                    }
                }
                if (logs[w] && log_lens[w] + r <= log_caps[w]) {
                    mem_copy(logs[w] + log_lens[w], tmp, (usize)r);
                    log_lens[w] += r;
                }
            } else {
                close(log_fds[w]);
                log_fds[w] = -1;
                open_logs--;
            }
        }
    }

    for (i32 w = 0; w < n_workers; ++w) {
        if (log_lens[w] > 0 && logs[w]) vui_write(1, logs[w], log_lens[w]);
        os_mem_free(logs[w]);
        if (res_fds[w] >= 0) {
            VuiWorkerResult wr;
            mem_zero(&wr, sizeof(wr));
            isize got = 0;
            while (got < (isize)sizeof(wr)) {
                isize r = read(res_fds[w], ((u8 *)&wr) + got, (usize)((isize)sizeof(wr) - got));
                if (r <= 0) break;
                got += r;
            }
            close(res_fds[w]);
            if (got == (isize)sizeof(wr)) vui_merge_result(agg, &wr);
            else agg->rc_viols++;
        }
        if (pids[w] > 0) {
            int st = 0;
            (void)waitpid(pids[w], &st, 0);
            if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) agg->rc_viols++;
        }
    }
}

/* ---- CLI Entry Point ---- */

static void vui_print_help(const char *argv0) {
    vui_printf(0,
        "Usage: %s [options]\n"
        "  --scenario <name|all>    Run named scenario or full suite (default: all + scripts + fuzz)\n"
        "  --list-scenarios         Print available built-in scenarios\n"
        "  --filter <substr>        Run only scenarios/scripts matching substring\n"
        "  --script <file|dir>      Run a .ndscript file or directory of .ndscript files\n"
        "  -j, --jobs <N>           Parallel worker count (default: auto up to 6)\n"
        "  --width <W> --height <H> --zoom <Z>  Viewport and UI scale for single scenario\n"
        "  --fuzz <steps> --seed <N>            Deterministic widget-tree fuzzer\n"
        "  --dump-tree              Print widget tree after running\n"
        "  --dump-on-fail <dir>     Write debug PNGs + tree.txt on first violation\n"
        "  --allow-overdraw <N>     Set max pixel overdraw limit (default: 20)\n"
        "  --self-test | -h, --help Run self-tests only or show help\n",
        argv0);
}

#if defined(__SANITIZE_ADDRESS__)
const char *__lsan_default_suppressions(void) { return "leak:libfontconfig\n"; }
#endif

static b32 vui_parse_i64(const char *s, i64 *out) { return str_parse_i64(str_from_cstr(s), out); }

int main(int argc, char **argv) {
    char vui_cfg[128];
    char vui_cache[128];
    cstr_fmt(vui_cfg, (isize)sizeof(vui_cfg), "/tmp/notedesk_vui_cfg_%d", (i32)getpid());
    cstr_fmt(vui_cache, (isize)sizeof(vui_cache), "/tmp/notedesk_vui_cache_%d", (i32)getpid());
    setenv("XDG_CONFIG_HOME", vui_cfg, 1);
    setenv("XDG_CACHE_HOME", vui_cache, 1);

    const char *scenario = 0;
    const char *filter = 0;
    const char *script_arg = 0;
    const char *dump_fail_dir = 0;
    i32 width = 1280;
    i32 height = 720;
    f32 zoom = 1.0f;
    i32 jobs_req = 0;
    i32 fuzz_steps = -1;
    u64 fuzz_seed = 1;
    i32 max_overdraw = UIV_DEF_MAX_OVERDRAW;
    b32 dump_tree = 0;
    b32 self_test_only = 0;

    for (i32 i = 1; i < argc; ++i) {
        const char *a = argv[i];
        i64 iv = 0;
        f64 fv = 1.0;
        if (cstr_eq(a, "-h") || cstr_eq(a, "--help")) {
            vui_print_help(argv[0]);
            return 0;
        } else if (cstr_eq(a, "--list-scenarios")) {
            for (isize k = 0; k < countof(kAllScenarios); ++k) vui_printf(0, "%s\n", kAllScenarios[k].name);
            for (isize k = 0; k < countof(kW15ScenNames); ++k) vui_printf(0, "%s\n", kW15ScenNames[k]);
            for (isize k = 0; k < countof(kW19ScenNames); ++k) vui_printf(0, "%s\n", kW19ScenNames[k]);
            return 0;
        } else if (cstr_eq(a, "--scenario") && i + 1 < argc) {
            scenario = argv[++i];
        } else if (cstr_eq(a, "--filter") && i + 1 < argc) {
            filter = argv[++i];
        } else if (cstr_eq(a, "--script") && i + 1 < argc) {
            script_arg = argv[++i];
        } else if ((cstr_eq(a, "-j") || cstr_eq(a, "--jobs")) && i + 1 < argc && vui_parse_i64(argv[++i], &iv)) {
            jobs_req = (i32)iv;
        } else if (cstr_eq(a, "--width") && i + 1 < argc && vui_parse_i64(argv[++i], &iv)) {
            width = (i32)iv;
        } else if (cstr_eq(a, "--height") && i + 1 < argc && vui_parse_i64(argv[++i], &iv)) {
            height = (i32)iv;
        } else if (cstr_eq(a, "--zoom") && i + 1 < argc && str_parse_f64(str_from_cstr(argv[++i]), &fv)) {
            zoom = (f32)fv;
        } else if (cstr_eq(a, "--fuzz") && i + 1 < argc && vui_parse_i64(argv[++i], &iv)) {
            fuzz_steps = (i32)iv;
        } else if (cstr_eq(a, "--seed") && i + 1 < argc && vui_parse_i64(argv[++i], &iv)) {
            fuzz_seed = (u64)iv;
        } else if (cstr_eq(a, "--dump-tree")) {
            dump_tree = 1;
        } else if (cstr_eq(a, "--self-test")) {
            self_test_only = 1;
        } else if (cstr_eq(a, "--dump-on-fail") && i + 1 < argc) {
            dump_fail_dir = argv[++i];
        } else if (cstr_eq(a, "--allow-overdraw") && i + 1 < argc && vui_parse_i64(argv[++i], &iv)) {
            max_overdraw = (i32)iv;
        } else {
            vui_printf(1, "ERR unknown option '%s' (try --help)\n", a);
            return 2;
        }
    }

    char exe_dir[PATH_CAP];
    exe_dir[0] = 0;
    os_get_app_dir(OS_DIR_EXE, "notedesk", exe_dir, (isize)sizeof(exe_dir));
    os_font_init(exe_dir);

    if (self_test_only) {
        i32 sf = vui_run_self_tests();
        os_font_shutdown();
        os_scratch_release();
        vui_rm_rf(vui_cfg);
        vui_rm_rf(vui_cache);
        return sf == 0 ? 0 : 1;
    }

    enum { MAX_JOBS = 256 };
    VuiJob *jobs = (VuiJob *)os_mem_calloc((usize)MAX_JOBS, sizeof(VuiJob));
    i32 n_jobs = 0;
    i32 st_viols = 0;
    i32 run_fuzz = 0;

    if (script_arg) {
        vui_collect_scripts(script_arg, jobs, &n_jobs, MAX_JOBS, filter);
        if (n_jobs == 0) {
            vui_printf(1, "ERR no .ndscript files found at '%s'\n", script_arg);
            st_viols++;
        }
        if (fuzz_steps > 0) run_fuzz = fuzz_steps;
    } else if (scenario && !cstr_eq(scenario, "all")) {
        vui_push_job(jobs, &n_jobs, MAX_JOBS, 0, scenario, width, height, zoom, 0);
        if (fuzz_steps > 0) run_fuzz = fuzz_steps;
    } else {
        if (!filter) st_viols += vui_run_self_tests();
        for (isize k = 0; k < countof(kAllScenarios); ++k)
            vui_push_job(jobs, &n_jobs, MAX_JOBS, 0, kAllScenarios[k].name, kAllScenarios[k].w, kAllScenarios[k].h, kAllScenarios[k].zoom, filter);
        for (isize k = 0; k < countof(kExtraRuns); ++k)
            vui_push_job(jobs, &n_jobs, MAX_JOBS, 0, kExtraRuns[k].name, kExtraRuns[k].w, kExtraRuns[k].h, kExtraRuns[k].zoom, filter);
        for (isize k = 0; k < countof(kW15ScenNames) + countof(kW19ScenNames); ++k) {
            const char *nm = (k < countof(kW15ScenNames)) ? kW15ScenNames[k] : kW19ScenNames[k - countof(kW15ScenNames)];
            vui_push_job(jobs, &n_jobs, MAX_JOBS, 0, nm, 1280, 720, 1.0f, filter);
            vui_push_job(jobs, &n_jobs, MAX_JOBS, 0, nm, 800, 600, 1.0f, filter);
        }
        vui_collect_scripts("tests/scripts", jobs, &n_jobs, MAX_JOBS, filter);
        run_fuzz = (fuzz_steps >= 0) ? fuzz_steps : (filter ? 0 : 60);
    }

    i32 n_workers = jobs_req;
    if (n_workers <= 0) {
        i64 ncpu = (i64)sysconf(_SC_NPROCESSORS_ONLN);
        n_workers = i32_clamp(1, (ncpu > 0) ? (i32)ncpu : 4, 6);
    }
    if (dump_tree || (scenario && !cstr_eq(scenario, "all")) || n_jobs <= 1) n_workers = 1;

    VuiWorkerResult agg = {0};
    if (n_jobs > 0 || run_fuzz > 0) {
        vui_run_pool(jobs, n_jobs, n_workers, max_overdraw, dump_tree, dump_fail_dir,
                     run_fuzz, fuzz_seed, &agg);
    }
    if (agg.fuzz_ran && agg.fuzz_passed) {
        vui_printf(0, "FUZZ_PASS seed=%llu steps=%d widgets_hit=%d max_overdraw=%d\n",
                   (u64)fuzz_seed, run_fuzz, agg.fuzz_hits, agg.fuzz_max_od);
    }

    i32 total_viols = st_viols + agg.rc_viols + agg.total_violations;
    b32 pass = (total_viols == 0 && agg.frames_checked > 0);
    vui_printf(0, "UI_VERIFY_SUMMARY scenarios=%d frames=%d widgets=%d max_overdraw=%d violations=%d status=%s\n",
               agg.scenarios_run, agg.frames_checked, agg.total_widgets,
               agg.max_overdraw, agg.total_violations, pass ? "PASS" : "FAIL");

    os_mem_free(jobs);
    os_font_shutdown();
    os_scratch_release();
    vui_rm_rf(vui_cfg);
    vui_rm_rf(vui_cache);
    return pass ? 0 : 1;
}
