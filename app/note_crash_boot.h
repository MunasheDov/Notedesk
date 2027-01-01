#pragma once

/*
 * app/note_crash_boot.h — Early Crash Handler Setup, Self-Test Trigger & Startup Fatal Error Dialogs.
 * Included by app/note_main.c. Pure C11, zero libc, Win64 -Wstack-usage=4096 safe.
 */

static void note_crash_boot_init(void) {
    ArenaTemp sc = scratch_begin(0, 0);
    char *cache = arena_push(sc.arena, char, PATH_CAP);
    char *cdir = arena_push(sc.arena, char, PATH_CAP);
    os_get_app_dir(OS_DIR_CACHE, "notedesk", cache, PATH_CAP);
    if (cache[0]) cstr_fmt(cdir, PATH_CAP, "%s/crashes", cache);
    else cstr_copy_cstr(cdir, PATH_CAP, "crashes");
    os_crash_init("NoteDesk", NOTE_VERSION_STR, cdir);
    scratch_end(sc);
}

static void note_crash_maybe_test_trigger(const char *const *argv, isize argc) {
    for (isize i = 0; i < argc; ++i) {
        if (argv[i] && cstr_eq(argv[i], "--test-crash")) {
            os_crash_set_context("Diagnostic --test-crash trigger");
            volatile int *bad = (volatile int *)0;
            *bad = 1;
        }
    }
}

static void note_boot_report_oom(void) {
    os_show_fatal_dialog("NoteDesk \xE2\x80\x94 Out of Memory",
                         "NoteDesk could not allocate memory to start.",
                         "Failed to allocate core application state (NoteApp).\n"
                         "Close other applications to free system memory and try again.", 0);
}

static void note_boot_report_window_err(void) {
    os_show_fatal_dialog("NoteDesk \xE2\x80\x94 Unable to Open Window",
                         "NoteDesk could not initialize a desktop window.",
                         "Possible causes:\n"
                         "  - On Linux: DISPLAY is not set, X11/XWayland is unreachable, or libX11.so.6 is missing.\n"
                         "  - On Windows: Desktop window creation failed.\n\n"
                         "If running headless, use --agent or --script mode.", 0);
}

static b32 note_boot_check_fonts_ready(void) {
    if (os_font_is_ready()) return 1;
    os_show_fatal_dialog("NoteDesk \xE2\x80\x94 Missing Fonts",
                         "NoteDesk could not load any fonts and cannot display text.",
                         "No usable bundled or system fonts could be loaded.\n\n"
                         "Possible causes:\n"
                         "  - On Linux: libfreetype.so.6 or libfontconfig.so.1 is not installed, or assets/fonts/ is missing.\n"
                         "  - On Windows: GDI / DirectWrite font initialization failed.\n\n"
                         "Make sure the assets/fonts folder is next to the NoteDesk executable or system fonts are installed.", 0);
    return 0;
}

static i32 note_boot_abort(NoteApp *app, b32 shut_font, b32 shut_win) {
    if (shut_font) os_font_shutdown();
    if (shut_win) os_window_shutdown();
    if (app) {
        note_app_shutdown(app);
        os_mem_free(app);
    }
    os_scratch_release();
    prof_shutdown();
    return 1;
}

static b32 note_cli_parse_size(const char *s, i32 *out_w, i32 *out_h) {
    if (!s || !s[0]) return 0;
    Str t = str_trim(str_from_cstr(s));
    Cut c = str_cut(t, ',');
    if (!c.ok) c = str_cut(t, 'x');
    if (!c.ok) c = str_cut(t, 'X');
    i64 pw = 0;
    i64 ph = 0;
    if (!c.ok || !str_parse_i64(str_trim(c.head), &pw) ||
        !str_parse_i64(str_trim(c.tail), &ph) || pw <= 0 || ph <= 0) {
        return 0;
    }
    if (out_w) *out_w = (i32)pw;
    if (out_h) *out_h = (i32)ph;
    return 1;
}
