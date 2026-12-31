/*
 * NoteDesk Headless Widget-Tree & G-Buffer UI Verifier CLI (Pure C11, Zero X11).
 * Uses bundled FreeType2 fonts + base/base_ui_verify.h to enforce widget unification,
 * overlap/occlusion invariants, viewport/text bounds, UTF-8 validity, and overdraw.
 */

#define _POSIX_C_SOURCE 200809L
#define BASE_UI_VERIFY 1
#define BASE_UI_VERIFY_IMPLEMENTATION

#include "base/base.h"
#include "app/note_ui.h"
#include "app/note_jobs.h"
#include "app/verify_ui_mocks.h"

#include <stdlib.h>
#include <unistd.h>

static void vui_write(b32 is_err, const char *s, isize n) {
    if (n > 0) {
        isize r = write(is_err ? 2 : 1, s, (usize)n);
        (void)r;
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

/* ---- Verifier Self-Tests ---- */

static b32 vui_has_viol(const UiVerify *v, UiViolCode code) {
    if (!v) return 0;
    for (i32 i = 0; i < v->violation_count; ++i) {
        if (v->violations[i].code == code) return 1;
    }
    return 0;
}

static void vui_st_begin(SwCanvas *c, UiVerify *v, u32 *px, i32 w, i32 h,
                         const OS_Input *inp, UiVerifyLayer layer) {
    canvas_init(c, px, w, h);
    c->verify = v;
    ui_verify_begin_frame(v, w, h, inp->mouse_x, inp->mouse_y, 1);
    UI_VERIFY_LAYER(c, layer);
}

static i32 vui_st_expect(UiVerify *v, UiViolCode code, const char *name) {
    (void)ui_verify_end_frame(v);
    if (!vui_has_viol(v, code)) {
        vui_printf(1, "SELF_TEST_FAIL %s did not trigger %s\n", name, ui_viol_code_name(code));
        return 1;
    }
    return 0;
}

static i32 vui_run_self_tests(void) {
    enum { W = 320, H = 200 };
    u32 *px = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
    UiVerify *v = ui_verify_create();
    if (!px || !v) {
        os_mem_free(px);
        ui_verify_destroy(v);
        return 1;
    }
    note_ui_verify_register_app(v);
    UiStyle st = note_make_ui_style(note_theme_get(THEME_DARK));
    OS_Input inp = { .mouse_x = 5, .mouse_y = 5 };
    SwCanvas c = {0};
    UiFrame uf = { .c = &c, .inp = &inp, .style = &st, .scale = 1.0f, .allow_input = 1 };
    Rect full = rect_make(0, 0, W, H);
    i32 fails = 0;

    /* 1. Clean frame + find_widget */
    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CONTENT);
    ui_surface_begin(&c, STR("root"), full, UI_WF_NONE);
    draw_rect_fill(&c, full, rgb_hex(0x16191F));
    (void)ui_button(&uf, rect_make(10, 10, 80, 26), STR("Alpha"), 12, 1, 0, 0, 0);
    (void)ui_button(&uf, rect_make(100, 10, 80, 26), STR("Beta"), 12, 1, 0, 0, 0);
    ui_surface_end(&c);
    UI_VERIFY_LAYER(&c, UI_LAYER_POPOVER);
    ui_surface_begin(&c, STR("pop"), rect_make(10, 10, 120, 40), UI_WF_NONE);
    draw_rect_fill(&c, rect_make(10, 10, 120, 40), rgb_hex(0x1B1F27));
    ui_surface_end(&c);
    if (ui_verify_end_frame(v) != 0) {
        vui_printf(1, "SELF_TEST_FAIL clean_frame got %d\n", v->frame_violations);
        fails++;
    }
    i32 fx = 0;
    i32 fy = 0;
    if (!ui_verify_find_widget(v, STR("Beta"), &fx, &fy, 0) || fx != 140 || fy != 23) {
        vui_printf(1, "SELF_TEST_FAIL find_widget got (%d,%d)\n", fx, fy);
        fails++;
    }
    /* 2. Raw hit probe -> UNOFFICIAL_WIDGET */
    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CONTENT);
    ui_surface_begin(&c, STR("root"), full, UI_WF_NONE);
    (void)rect_contains(rect_make(20, 20, 60, 24), inp.mouse_x, inp.mouse_y);
    ui_surface_end(&c);
    fails += vui_st_expect(v, UI_VIOL_UNOFFICIAL_WIDGET, "raw_hit");
    /* 3. Unowned draw -> UNOFFICIAL_WIDGET */
    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CONTENT);
    draw_rect_fill(&c, rect_make(20, 20, 40, 20), rgb_hex(0xFF0000));
    fails += vui_st_expect(v, UI_VIOL_UNOFFICIAL_WIDGET, "unowned_draw");
    /* 4. Unregistered widget site -> UNREGISTERED_WIDGET_SITE */
    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CONTENT);
    UI_VERIFY_SCOPE_BEGIN(&c, UI_WT_BUTTON, UI_WK_INTERACTIVE, STR("rogue"), rect_make(10, 10, 50, 24),
                          UI_WF_ENABLED, __FILE__, __FILE__, __LINE__);
    draw_rect_fill(&c, rect_make(10, 10, 50, 24), rgb_hex(0x333333));
    UI_VERIFY_SCOPE_END(&c);
    fails += vui_st_expect(v, UI_VIOL_UNREGISTERED_SITE, "rogue_site");
    /* 5. Same-layer sibling overlap -> ILLEGAL_OVERLAP */
    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CONTENT);
    ui_surface_begin(&c, STR("root"), full, UI_WF_NONE);
    (void)ui_button(&uf, rect_make(10, 10, 80, 26), STR("One"), 12, 1, 0, 0, 0);
    (void)ui_button(&uf, rect_make(50, 10, 80, 26), STR("Two"), 12, 1, 0, 0, 0);
    ui_surface_end(&c);
    fails += vui_st_expect(v, UI_VIOL_ILLEGAL_OVERLAP, "sibling_overlap");
    /* 6. Same-layer occlusion -> HIDDEN_WIDGET */
    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CONTENT);
    ui_surface_begin(&c, STR("root"), full, UI_WF_NONE);
    (void)ui_button(&uf, rect_make(20, 20, 50, 22), STR("Buried"), 12, 1, 0, 0, 0);
    (void)ui_button(&uf, rect_make(10, 10, 90, 40), STR("Cover"), 12, 1, 0, 0, 0);
    ui_surface_end(&c);
    fails += vui_st_expect(v, UI_VIOL_HIDDEN_WIDGET, "same_layer_occlude");
    /* 7. Viewport overflow -> VIEWPORT_OVERFLOW */
    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CHROME);
    ui_surface_begin(&c, STR("bar"), rect_make(0, 0, W, 30), UI_WF_NONE);
    (void)ui_button(&uf, rect_make(W - 20, 2, 80, 24), STR("Offscreen"), 12, 1, 0, 0, 0);
    ui_surface_end(&c);
    fails += vui_st_expect(v, UI_VIOL_VIEWPORT_OVERFLOW, "offscreen_btn");
    /* 8. Text overflow -> TEXT_OVERFLOW */
    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CHROME);
    ui_surface_begin(&c, STR("bar"), rect_make(0, 0, W, 30), UI_WF_NONE);
    (void)ui_button(&uf, rect_make(10, 2, 24, 24), STR("WayTooWideLabel"), 12, 1, 0, 0, 0);
    ui_surface_end(&c);
    fails += vui_st_expect(v, UI_VIOL_TEXT_OVERFLOW, "clipped_text");
    /* 9. Corrupt UTF-8 -> CORRUPT_TEXT */
    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CONTENT);
    ui_surface_begin(&c, STR("root"), full, UI_WF_NONE);
    static const char kBadUtf8[4] = { 'A', (char)0xFF, 'B', 0 };
    draw_text(&c, OS_FONT_REGULAR, 12, 10, 10, str_make(kBadUtf8, 3), st.text);
    ui_surface_end(&c);
    fails += vui_st_expect(v, UI_VIOL_CORRUPT_TEXT, "bad_utf8");
    /* 10. Excessive overdraw -> EXCESSIVE_OVERDRAW */
    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CONTENT);
    ui_surface_begin(&c, STR("root"), full, UI_WF_NONE);
    for (i32 k = 0; k < 24; ++k) draw_rect_fill(&c, rect_make(10, 10, 20, 20), rgb_hex(0x222222));
    ui_surface_end(&c);
    fails += vui_st_expect(v, UI_VIOL_EXCESSIVE_OVERDRAW, "overdraw");
    /* 11. Unbalanced clip stack -> STACK_IMBALANCE */
    vui_st_begin(&c, v, px, W, H, &inp, UI_LAYER_CONTENT);
    canvas_push_clip(&c, full);
    fails += vui_st_expect(v, UI_VIOL_STACK_IMBALANCE, "clip_leak");

    os_mem_free(px);
    ui_verify_destroy(v);
    if (fails == 0) vui_printf(0, "UI_VERIFY_SELFTEST 11/11 PASS\n");
    return fails;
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
        "/* NoteDesk sample C11 unit for headless UI verification */\n"
        "#include <stdint.h>\n"
        "typedef struct { int32_t x; int32_t y; const char *label; } NoteSampleNode;\n"
        "static int32_t compute_checksum(const char *s, int32_t len) {\n"
        "    int32_t acc = 0x1337;\n"
        "    for (int32_t i = 0; i < len; ++i) acc = (acc * 31) ^ (int32_t)(unsigned char)s[i];\n"
        "    return acc;\n"
        "}\n"
        "/* A deliberately long line to exercise horizontal scroll and word wrap across viewports: NoteDesk renders piece-table text smoothly with zero full-file copies. */\n"
        "int32_t run_demo(NoteSampleNode *node) {\n"
        "    if (!node || !node->label) return -1;\n"
        "    int32_t total = compute_checksum(node->label, 12);\n"
        "    return total + node->x + node->y;\n"
        "}\n"
        "\t// Tab-indented comment with trailing spaces   \n"
        "const char *kGreeting = \"Hello, NoteDesk!\";\n";

    static const char kSampleCjk[] =
        "# Multilingual CJK & UTF-8 Notes\n"
        "\n"
        "- Japanese: \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\xE3\x83\x86\xE3\x82\xAD\xE3\x82\xB9\xE3\x83\x88\xE3\x82\xA8\xE3\x83\x87\xE3\x82\xA3\xE3\x82\xBF (NoteDesk)\n"
        "- Chinese:  \xE4\xB8\xAD\xE6\x96\x87\xE7\xBC\x96\xE8\xBE\x91\xE5\x99\xA8\xE6\xB5\x8B\xE8\xAF\x95\xE2\x80\x94\xE5\xBF\xAB\xE9\x80\x9F\xE8\xBD\xBB\xE9\x87\x8F\n"
        "- Korean:   \xED\x95\x9C\xEA\xB5\xAD\xEC\x96\xB4 \xEB\xA9\x94\xEB\xAA\xA8\xEC\x9E\xA5 \xED\x85\x8C\xEC\x8A\xA4\xED\x8A\xB8 \xEB\xAC\xB8\xEC\x9E\xA5\n"
        "- Mixed:    alpha \xE6\xBC\xA2\xE5\xAD\x97 \xE3\x81\x8B\xE3\x81\xAA \xED\x95\x9C\xEA\xB8\x80 12345\n";

    static const char kSampleScratch[] =
        "Scratch Pad TODO:\n"
        "  1. Verify word wrap and line gutter alignment\n"
        "  2. Check popover anchoring at 800x600 and 1920x1080@1.5x\n"
        "  3. Ensure zero illegal widget overlaps\n";

    app->theme_id = THEME_DARK;
    app->zoom = 1.0f;
    app->dpi_scale = 1.0f;
    app->editor_font_size = NOTE_FONT_SIZE_DEF;
    app->show_line_numbers = 1;
    app->word_wrap = 1;
    app->show_whitespace = 0;
    app->syntax_highlight = 1;
    app->scroll_smooth = 0;

    /* Tab 0: C source file (non-scratch, dirty for confirm_close tests) */
    NoteTab *t0 = &app->tabs[0];
    t0->is_scratch = 0;
    cstr_copy_cstr(t0->path, (isize)sizeof(t0->path), "/tmp/notedesk_vui_demo/main.c");
    cstr_copy_cstr(t0->display_title, (isize)sizeof(t0->display_title), "main.c");
    doc_set_text_mem(&t0->doc, STR(kSampleC));
    t0->lang = SYN_LANG_C;
    t0->lang_manual = 0;
    t0->doc.dirty = 1;
    doc_move_cursor(&t0->doc, 110, 0);

    /* Tab 1: Mixed CJK UTF-8 note */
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

    /* Tab 2: Scratch tab */
    i32 idx2 = note_app_new_scratch_tab(app, 0);
    if (idx2 >= 0) {
        NoteTab *t2 = &app->tabs[idx2];
        doc_set_text_mem(&t2->doc, STR(kSampleScratch));
        t2->doc.dirty = 0;
        note_app_refresh_tab_meta(app, t2);
    }

    app->active_tab = 0;

    /* Populate sample recent real + scratch entries */
    app->recent_count = 0;
    note_app_record_recent(app, "/tmp/notedesk_vui_demo/scratch_001.txt", "Scratch Pad TODO", 1);
    note_app_record_recent(app, "/tmp/notedesk_vui_demo/notes_todo.md", "notes_todo.md", 0);
    note_app_record_recent(app, "/tmp/notedesk_vui_demo/cjk_notes.md", "cjk_notes.md", 0);
    note_app_record_recent(app, "/tmp/notedesk_vui_demo/main.c", "main.c", 0);

    /* Populate updater fixture with UPD_STAGE_AVAILABLE + multi-version changelog */
    mem_zero(&app->updater, sizeof(app->updater));
    app->updater.stage = UPD_STAGE_AVAILABLE;
    cstr_copy_cstr(app->updater.available_version, (isize)sizeof(app->updater.available_version), "0.2.0");
    cstr_copy_cstr(app->updater.download_url, (isize)sizeof(app->updater.download_url),
                   "https://example.invalid/notedesk-0.2.0-linux-x64");
    app->updater.expected_size = 248 * 1024;
    cstr_copy_cstr(app->updater.changelog, (isize)sizeof(app->updater.changelog),
                   "## 0.2.0\n"
                   "- Headless G-buffer UI verifier with full popover coverage\n"
                   "- Improved CJK word wrapping and whitespace rendering\n"
                   "- Multi-tab reorder and scratch persistence polish\n"
                   "\n"
                   "## 0.1.0\n"
                   "- Initial pure C11 NoteDesk release with memory-mapped piece table\n"
                   "- Syntax highlighting, Find & Replace, and Dark/Light themes\n");
}

static i32 vui_step_frame(VuiSession *s, const char *label) {
    vui_ensure_fb(s, s->w, s->h);
    s->now_sec += 0.016;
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

    for (i32 i = 0; i < OS_MBTN_COUNT; ++i) {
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

#include "app/verify_ui_extra.h"

/* ---- Built-In Scenarios ---- */

static i32 vui_run_scenario(VuiSession *s, const char *name, i32 w, i32 h, f32 zoom) {
    s->scenarios_run++;
    vui_reset_app(s, w, h, zoom);
    NoteApp *app = s->app;
    i32 viols = 0;

    if (cstr_eq(name, "dark_editor")) {
        app->theme_id = THEME_DARK;
        app->show_line_numbers = 1;
        app->word_wrap = 1;
        app->syntax_highlight = 1;
        app->active_tab = 0;
        viols += vui_step_frame(s, name);
        app->active_tab = 1;
        viols += vui_step_frame(s, name);
        app->active_tab = 2;
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "light_editor")) {
        app->theme_id = THEME_LIGHT;
        app->show_whitespace = 1;
        app->show_line_numbers = 1;
        app->word_wrap = 0;
        app->active_tab = 0;
        NoteTab *t = note_app_active_tab(app);
        if (t) {
            doc_move_cursor(&t->doc, 75, 0);
            doc_move_cursor(&t->doc, 185, 1);
        }
        viols += vui_step_frame(s, name);
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "no_gutter_wrap")) {
        app->show_line_numbers = 0;
        app->word_wrap = 1;
        app->show_whitespace = 1;
        app->editor_font_size = 22;
        app->active_tab = 0;
        viols += vui_step_frame(s, name);
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "find_replace")) {
        app->active_tab = 0;
        viols += vui_step_frame(s, name);
        note_app_open_find(app, 1);
        textbox_set(&app->find_box, STR("int32_t"));
        textbox_set(&app->replace_box, STR("i32"));
        app->find_query_hash = 0;
        viols += vui_step_frame(s, name);
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "goto_line")) {
        app->active_tab = 0;
        viols += vui_step_frame(s, name);
        note_app_open_goto(app);
        textbox_set(&app->goto_box, STR("12"));
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "settings_theme")) {
        viols += vui_step_frame(s, name);
        note_app_toggle_popover(app, POP_SETTINGS);
        app->settings_sub_open = SETTINGS_SUB_THEME;
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "settings_font")) {
        viols += vui_step_frame(s, name);
        note_app_toggle_popover(app, POP_SETTINGS);
        app->settings_sub_open = SETTINGS_SUB_FONT;
        note_app_ensure_font_families(app);
        textbox_set(&app->font_search_box, STR("Mono"));
        app->focus = FOCUS_FONT_SEARCH;
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "updater")) {
        viols += vui_step_frame(s, name);
        note_app_toggle_popover(app, POP_UPDATER);
        app->updater_source_open = 1;
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "confirm_close")) {
        viols += vui_step_frame(s, name);
        app->popover = POP_CONFIRM_CLOSE;
        app->confirm_close_tab = 0;
        app->confirm_quit_after = 0;
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "ime_preedit")) {
        viols += vui_step_frame(s, name);
        Str pre = STR("にほんご変換");
        mem_copy(s->inp.ime_preedit, pre.data, (usize)pre.len);
        s->inp.ime_len = pre.len;
        s->inp.ime_cursor = pre.len;
        s->inp.ime_target_start = 0;
        s->inp.ime_target_end = 12;
        s->inp.ime_active = 1;
        s->inp.ime_changed = 1;
        viols += vui_step_frame(s, name);
        note_app_open_find(app, 1);
        textbox_set(&app->find_box, STR("main"));
        mem_copy(s->inp.ime_preedit, pre.data, (usize)pre.len);
        s->inp.ime_len = pre.len;
        s->inp.ime_cursor = 6;
        s->inp.ime_target_start = 0;
        s->inp.ime_target_end = 6;
        s->inp.ime_active = 1;
        s->inp.ime_changed = 1;
        viols += vui_step_frame(s, name);
        s->inp.ime_active = 0;
        s->inp.ime_len = 0;
        s->inp.ime_changed = 1;
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "classic_menus_and_autofold")) {
        app->classic_menus = 1;
        viols += vui_step_frame(s, name);
        static const NotePopoverKind kMenus[] = {
            POP_MENU_FILE, POP_MENU_EDIT, POP_MENU_VIEW, POP_TOOLS, POP_MENU_HELP
        };
        for (isize mi = 0; mi < countof(kMenus); ++mi) {
            note_app_toggle_popover(app, kMenus[mi]);
            app->menu_kb_active = 1;
            app->menu_sel_idx = 0;
            viols += vui_step_frame(s, name);
            if (kMenus[mi] == POP_MENU_FILE) {
                i32 nav_bot = app->anchors.tabs_h + app->anchors.tool_h;
                b32 found_pop = 0;
                for (i32 ni = 1; ni <= s->verify->node_count; ++ni) {
                    const UiWidgetNode *nd = &s->verify->nodes[ni];
                    if (nd->type_id == NOTE_WT_POPOVER) {
                        found_pop = 1;
                        if (nd->rect.y != i32_max(0, nav_bot - 1) ||
                            nd->rect.x != app->anchors.menu_file_btn.x) {
                            vui_printf(1, "ASSERT_FAIL %s menu gap/align (%d,%d) vs (%d,%d)\n",
                                       name, nd->rect.x, nd->rect.y,
                                       app->anchors.menu_file_btn.x, i32_max(0, nav_bot - 1));
                            viols++;
                        }
                        /* Sweep mouse across first 3 rows to verify clean single-highlight hover */
                        s->inp.mouse_x = nd->rect.x + 24;
                        s->inp.mouse_y = nd->rect.y + 14;
                        viols += vui_step_frame(s, name);
                        s->inp.mouse_y = nd->rect.y + 38;
                        viols += vui_step_frame(s, name);
                        if (app->menu_kb_active || app->menu_sel_idx != 1) {
                            vui_printf(1, "ASSERT_FAIL %s hover tracking kb=%d sel=%d\n",
                                       name, app->menu_kb_active, app->menu_sel_idx);
                            viols++;
                        }
                        s->inp.mouse_x = -1;
                        s->inp.mouse_y = -1;
                        break;
                    }
                }
                if (!found_pop) {
                    vui_printf(1, "ASSERT_FAIL %s missing popover node\n", name);
                    viols++;
                }
            }
        }
        note_app_toggle_popover(app, POP_HELP);
        viols += vui_step_frame(s, name);
        {
            /* Verify flush top-right window-chrome buttons on POP_HELP (0px gap, full header h) */
            i32 close_i = IDX_NONE;
            i32 cl_i = IDX_NONE;
            i32 kb_i = IDX_NONE;
            for (i32 ni = 1; ni <= s->verify->node_count; ++ni) {
                const UiWidgetNode *nd = &s->verify->nodes[ni];
                Str nid = str_from_cstr(nd->id);
                if (nd->type_id == NOTE_WT_WIN_BTN && str_contains_nocase(nid, STR("close")) &&
                    nd->rect.y > app->anchors.tabs_h) {
                    close_i = ni;
                } else if (nd->type_id == UI_WT_BUTTON &&
                           str_contains_nocase(nid, STR("Changelog\xE2\x80\xA6"))) {
                    cl_i = ni;
                } else if (nd->type_id == UI_WT_BUTTON &&
                           str_contains_nocase(nid, STR("Keybindings\xE2\x80\xA6"))) {
                    kb_i = ni;
                }
            }
            if (close_i < 0 || cl_i < 0 || kb_i < 0) {
                vui_printf(1, "ASSERT_FAIL %s missing POP_HELP header buttons (c=%d cl=%d kb=%d)\n",
                           name, close_i, cl_i, kb_i);
                viols++;
            } else {
                UiVRect cr = s->verify->nodes[close_i].rect;
                UiVRect lr = s->verify->nodes[cl_i].rect;
                UiVRect kr = s->verify->nodes[kb_i].rect;
                if (lr.y != cr.y || lr.h != cr.h || lr.x + lr.w != cr.x ||
                    kr.y != cr.y || kr.h != cr.h || kr.x + kr.w != lr.x) {
                    vui_printf(1, "ASSERT_FAIL %s POP_HELP header buttons not flush/contiguous\n", name);
                    viols++;
                }
            }
        }
        note_app_toggle_popover(app, POP_CHANGELOG);
        viols += vui_step_frame(s, name);
        note_app_close_popover(app, 0);
        app->classic_menus = 0;
        viols += vui_step_frame(s, name);
        if (w <= 560 && !app->toolbar_auto_folded) {
            vui_printf(1, "ASSERT_FAIL %s expected auto-fold at w=%d\n", name, w);
            viols++;
        }
    } else {
        static const struct { const char *name; NotePopoverKind kind; } kSimplePops[] = {
            { "settings", POP_SETTINGS },
            { "tools",    POP_TOOLS },
            { "recent",   POP_RECENT },
            { "lang",     POP_LANG },
            { "eol",      POP_EOL },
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
            viols += vui_run_extra_scenario(s, name, &matched);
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

/* ---- Deterministic Widget-Tree Fuzzer ---- */

static b32 vui_fuzz_skip_widget(const char *id) {
    Str s = str_from_cstr(id);
    if (str_contains_nocase(s, STR("win_btn:close"))) return 1;
    if (str_contains_nocase(s, STR("Open"))) return 1;
    if (str_contains_nocase(s, STR("Save"))) return 1;
    if (str_contains_nocase(s, STR("Restart"))) return 1;
    return 0;
}

static i32 vui_run_fuzz(VuiSession *s, i32 steps, u64 seed) {
    if (steps <= 0) return 0;
    if (steps > 2000) steps = 2000;
    vui_reset_app(s, 1280, 720, 1.0f);
    i32 total_viols = vui_step_frame(s, "fuzz_init");
    total_viols += vui_step_frame(s, "fuzz_init");
    u64 rng = seed ? seed : 0xDBCA5E123456789AuLL;
    i32 widgets_hit = 0;

    for (i32 st = 0; st < steps; ++st) {
        rng ^= rng << 13;
        rng ^= rng >> 7;
        rng ^= rng << 17;
        i32 pick = (i32)(rng % 10u);

        if (pick < 6 && s->verify->node_count > 0) {
            i32 inter_slots[512];
            i32 n_inter = 0;
            for (i32 i = 1; i <= s->verify->node_count && n_inter < 512; ++i) {
                const UiWidgetNode *nd = &s->verify->nodes[i];
                if (nd->kind != UI_WK_INTERACTIVE) continue;
                if (nd->clipped_rect.w <= 2 || nd->clipped_rect.h <= 2) continue;
                if (vui_fuzz_skip_widget(nd->id)) continue;
                inter_slots[n_inter++] = i;
            }
            if (n_inter > 0) {
                const UiWidgetNode *nd = &s->verify->nodes[inter_slots[(rng >> 8) % (u64)n_inter]];
                s->inp.mouse_x = nd->clipped_rect.x + nd->clipped_rect.w / 2;
                s->inp.mouse_y = nd->clipped_rect.y + nd->clipped_rect.h / 2;
                if (pick < 4) {
                    s->inp.btn_down[OS_MBTN_LEFT] = 1;
                    s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
                    widgets_hit++;
                    i32 v1 = vui_step_frame(s, "fuzz");
                    s->inp.btn_down[OS_MBTN_LEFT] = 0;
                    s->inp.btn_released[OS_MBTN_LEFT] = 1;
                    if (v1 > 0) {
                        vui_printf(1, "FUZZ_FAIL seed=%llu step=%d widget=%s violations=%d\n",
                                   (u64)seed, st, nd->id, v1);
                        return total_viols + v1;
                    }
                }
            }
        } else if (pick < 8) {
            s->inp.scroll_y = (f32)((i32)((rng >> 12) % 5u) - 2);
        } else if (pick == 8) {
            static const OS_Key kKeys[] = {
                OS_KEY_ESCAPE, OS_KEY_F, OS_KEY_H, OS_KEY_G, OS_KEY_Z, OS_KEY_PAGE_DOWN
            };
            static const u32 kMods[] = {
                0, OS_MOD_CTRL, OS_MOD_CTRL, OS_MOD_CTRL, OS_MOD_ALT, 0
            };
            i32 ki = (i32)((rng >> 16) % (u64)countof(kKeys));
            s->inp.keys[0].key = kKeys[ki];
            s->inp.keys[0].mods = kMods[ki];
            s->inp.key_count = 1;
        } else {
            static const i32 kW[] = { 800, 1280, 1920 };
            static const i32 kH[] = { 600, 720, 1080 };
            i32 ri = (i32)((rng >> 16) % (u64)countof(kW));
            vui_ensure_fb(s, kW[ri], kH[ri]);
        }

        i32 fv = vui_step_frame(s, "fuzz");
        if (fv > 0) {
            vui_printf(1, "FUZZ_FAIL seed=%llu step=%d violations=%d\n", (u64)seed, st, fv);
            return total_viols + fv;
        }
    }

    vui_printf(0, "FUZZ_PASS seed=%llu steps=%d widgets_hit=%d max_overdraw=%d\n",
               (u64)seed, steps, widgets_hit, s->verify->max_overdraw_seen);
    return total_viols;
}

/* ---- CLI Entry Point ---- */

static void vui_print_help(const char *argv0) {
    vui_printf(0,
        "Usage: %s [options]\n"
        "Headless Widget-Tree & G-Buffer UI Verifier for NoteDesk.\n\n"
        "Options:\n"
        "  --scenario <name|all>    Run named scenario or full validation suite (default: all + fuzz)\n"
        "  --list-scenarios         Print available built-in scenarios\n"
        "  --width <W> --height <H> Viewport size for single scenario (default: 1280x720)\n"
        "  --zoom <Z>               UI scale factor (default: 1.0)\n"
        "  --fuzz <steps>           Run deterministic widget-tree fuzzer (default: 60 in full suite)\n"
        "  --seed <N>               Fuzzer RNG seed (default: 1)\n"
        "  --dump-tree              Print widget tree after running\n"
        "  --dump-on-fail <dir>     Write frame/widgets/overdraw PNGs + tree.txt on first violation\n"
        "  --allow-overdraw <N>     Set max pixel overdraw limit (default: 20)\n"
        "  --self-test              Run verifier self-tests only\n"
        "  -h, --help               Show this help\n",
        argv0);
}

#if defined(__SANITIZE_ADDRESS__)
const char *__lsan_default_suppressions(void) {
    return "leak:libfontconfig\n";
}
#endif

static b32 vui_parse_i64(const char *s, i64 *out) {
    return str_parse_i64(str_from_cstr(s), out);
}

int main(int argc, char **argv) {
    static const char *const kAllScenarios[] = {
        "dark_editor", "light_editor", "no_gutter_wrap", "find_replace", "goto_line",
        "settings", "settings_theme", "settings_font", "tools", "recent",
        "lang", "eol", "updater", "confirm_close",
        "wide_margin_ultrawide", "hidpi_2x", "distraction_free",
        "settings_margin_pin", "binary_file", "fitts_scroll_find_caret",
        "polish_popovers_and_hscroll", "command_palette_and_drop", "markdown_raw_and_wysiwyg",
        "previews_and_click_open", "visual_nav_and_scroll_clamp",
        "md_codeblock_images_and_checkbox", "drag_text_and_keep_in_view",
        "md_wrap_click_hscroll_and_overlays", "ime_preedit", "classic_menus_and_autofold",
    };

    char vui_cfg[128];
    char vui_cache[128];
    cstr_fmt(vui_cfg, (isize)sizeof(vui_cfg), "/tmp/notedesk_vui_cfg_%d", (i32)getpid());
    cstr_fmt(vui_cache, (isize)sizeof(vui_cache), "/tmp/notedesk_vui_cache_%d", (i32)getpid());
    setenv("XDG_CONFIG_HOME", vui_cfg, 1);
    setenv("XDG_CACHE_HOME", vui_cache, 1);

    const char *scenario = 0;
    const char *dump_fail_dir = 0;
    i32 width = 1280;
    i32 height = 720;
    f32 zoom = 1.0f;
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
            for (isize k = 0; k < countof(kAllScenarios); ++k) vui_printf(0, "%s\n", kAllScenarios[k]);
            return 0;
        } else if (cstr_eq(a, "--scenario") && i + 1 < argc) {
            scenario = argv[++i];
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
        return sf == 0 ? 0 : 1;
    }

    VuiSession sess = {0};
    sess.verify = ui_verify_create();
    if (!sess.verify) {
        vui_printf(1, "ERR failed to allocate UiVerify\n");
        return 1;
    }
    sess.verify->max_overdraw = max_overdraw;
    note_ui_verify_register_app(sess.verify);
    sess.dump_tree = dump_tree;
    sess.dump_on_fail_dir = dump_fail_dir;

    i32 rc_viols = 0;
    if (scenario && !cstr_eq(scenario, "all")) {
        rc_viols += vui_run_scenario(&sess, scenario, width, height, zoom);
        if (fuzz_steps > 0) rc_viols += vui_run_fuzz(&sess, fuzz_steps, fuzz_seed);
    } else {
        rc_viols += vui_run_self_tests();
        for (isize k = 0; k < countof(kAllScenarios); ++k) {
            rc_viols += vui_run_scenario(&sess, kAllScenarios[k], 1280, 720, 1.0f);
        }
        static const struct { const char *name; i32 w; i32 h; f32 zoom; } kExtraRuns[] = {
            { "dark_editor",   800,  600,  1.0f },
            { "find_replace",  800,  600,  1.0f },
            { "settings",      800,  600,  1.0f },
            { "updater",       800,  600,  1.0f },
            { "confirm_close",               800,  600,  1.0f },
            { "polish_popovers_and_hscroll", 800,  600,  1.0f },
            { "command_palette_and_drop",    800,  600,  1.0f },
            { "markdown_raw_and_wysiwyg",    800,  600,  1.0f },
            { "previews_and_click_open",          800,  600,  1.0f },
            { "visual_nav_and_scroll_clamp",      800,  600,  1.0f },
            { "md_codeblock_images_and_checkbox",   800,  600,  1.0f },
            { "drag_text_and_keep_in_view",         800,  600,  1.0f },
            { "md_wrap_click_hscroll_and_overlays", 800,  600,  1.0f },
            { "ime_preedit",                        800,  600,  1.0f },
            { "classic_menus_and_autofold",         800,  600,  1.0f },
            { "classic_menus_and_autofold",         540,  600,  1.0f },
            { "dark_editor",   1920, 1080, 1.5f },
            { "light_editor",  1920, 1080, 1.5f },
            { "settings",      1920, 1080, 1.5f },
            { "updater",       1920, 1080, 1.5f },
            { "markdown_raw_and_wysiwyg", 1920, 1080, 1.5f },
        };
        for (isize k = 0; k < countof(kExtraRuns); ++k) {
            rc_viols += vui_run_scenario(&sess, kExtraRuns[k].name,
                                         kExtraRuns[k].w, kExtraRuns[k].h, kExtraRuns[k].zoom);
        }

        i32 fsteps = (fuzz_steps >= 0) ? fuzz_steps : 60;
        if (fsteps > 0) rc_viols += vui_run_fuzz(&sess, fsteps, fuzz_seed);
    }

    b32 pass = (rc_viols == 0 && sess.verify->total_violations == 0 && sess.verify->frames_checked > 0);
    vui_printf(0, "UI_VERIFY_SUMMARY scenarios=%d frames=%d widgets=%d max_overdraw=%d violations=%d status=%s\n",
               sess.scenarios_run, sess.verify->frames_checked, sess.verify->total_widgets_seen,
               sess.verify->max_overdraw_seen, sess.verify->total_violations, pass ? "PASS" : "FAIL");

    if (sess.app) {
        note_app_shutdown(sess.app);
        os_mem_free(sess.app);
    }
    os_mem_free(sess.fb);
    ui_verify_destroy(sess.verify);
    os_font_shutdown();
    os_scratch_release();
    return pass ? 0 : 1;
}
