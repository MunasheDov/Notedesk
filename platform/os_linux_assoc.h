#pragma once

/*
 * Linux XDG "Open With" Registration (included by platform/os_linux_sys.c).
 * Installs/removes user-scoped ~/.local/share/applications/<slug>.desktop and
 * ~/.local/share/icons/hicolor/256x256/apps/<slug>.png without root privileges.
 * Zero app-domain references.
 */

enum {
    LINUX_ASSOC_SLUG_CAP  = 128,
    LINUX_ASSOC_EXEC_CAP  = 1536,
    LINUX_ASSOC_BODY_CAP  = 4096,
    LINUX_ASSOC_FILE_MODE = 0644,
};

static void linux_assoc_build_slug(const char *app_name, char *out, isize cap) {
    if (!out || cap <= 1) return;
    isize n = 0;
    for (const char *p = app_name ? app_name : ""; *p && n + 1 < cap; ++p) {
        u8 c = (u8)*p;
        if (ascii_is_alnum(c)) {
            out[n++] = (char)ascii_lower(c);
        } else if (c == '-' || c == '_') {
            out[n++] = (char)c;
        }
    }
    if (n == 0) {
        cstr_copy_cstr(out, cap, "app");
    } else {
        out[n] = 0;
    }
}

static b32 linux_assoc_data_home(char *out, isize cap) {
    if (!out || cap <= 1) return 0;
    out[0] = 0;
    const char *xdg = getenv("XDG_DATA_HOME");
    if (xdg && xdg[0]) {
        cstr_copy_cstr(out, cap, xdg);
    } else {
        const char *home = getenv("HOME");
        if (!home || !home[0]) return 0;
        isize hlen = cstr_len(home);
        while (hlen > 1 && home[hlen - 1] == '/') hlen--;
        cstr_fmt(out, cap, "%.*s/.local/share", (i32)hlen, home);
    }
    isize n = cstr_len(out);
    while (n > 1 && out[n - 1] == '/') {
        out[--n] = 0;
    }
    return out[0] != 0;
}

static void linux_assoc_escape_exec(const char *src, char *dst, isize cap) {
    if (!dst || cap <= 1) return;
    isize n = 0;
    for (const char *p = src ? src : ""; *p && n + 1 < cap; ++p) {
        char c = *p;
        if (c == '\\' || c == '"' || c == '$' || c == '`') {
            if (n + 2 >= cap) break;
            dst[n++] = '\\';
        }
        dst[n++] = c;
    }
    dst[n] = 0;
}

static void linux_assoc_update_desktop_db(const char *apps_dir) {
    if (!apps_dir || !apps_dir[0]) return;
    pid_t pid = fork();
    if (pid < 0) return;
    if (pid == 0) {
        int dn = open("/dev/null", O_RDWR | O_CLOEXEC);
        if (dn >= 0) {
            dup2(dn, STDIN_FILENO);
            dup2(dn, STDOUT_FILENO);
            dup2(dn, STDERR_FILENO);
            if (dn > STDERR_FILENO) close(dn);
        }
        linux_close_extra_fds();
        execlp("update-desktop-database", "update-desktop-database", apps_dir, (char *)0);
        _exit(LINUX_EXIT_EXEC_FAIL);
    }
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {
    }
}

b32 os_register_open_with(const char *app_name, const char *exe_path,
                          const char *const *exts, isize ext_count,
                          const u8 *icon_png, isize icon_png_len) {
    (void)exts;
    (void)ext_count;
#if defined(OS_HEADLESS_NO_DESKTOP) && OS_HEADLESS_NO_DESKTOP
    (void)app_name;
    (void)exe_path;
    (void)icon_png;
    (void)icon_png_len;
    return 1;
#endif
    if (!app_name || !app_name[0]) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *slug = arena_push(scratch.arena, char, LINUX_ASSOC_SLUG_CAP);
    char *data_home = arena_push(scratch.arena, char, LINUX_FS_PATH_CAP);
    char *exe_buf = arena_push(scratch.arena, char, LINUX_FS_PATH_CAP);
    char *exec_esc = arena_push(scratch.arena, char, LINUX_ASSOC_EXEC_CAP);
    char *dir_buf = arena_push(scratch.arena, char, LINUX_FS_PATH_CAP);
    char *path_buf = arena_push(scratch.arena, char, LINUX_FS_PATH_CAP);
    char *body = arena_push(scratch.arena, char, LINUX_ASSOC_BODY_CAP);

    const char *exe = exe_path;
    if (!exe || !exe[0]) {
        if (!os_get_exe_path(exe_buf, LINUX_FS_PATH_CAP) || !exe_buf[0]) {
            scratch_end(scratch);
            return 0;
        }
        exe = exe_buf;
    }

    if (!linux_assoc_data_home(data_home, LINUX_FS_PATH_CAP)) {
        scratch_end(scratch);
        return 0;
    }
    linux_assoc_build_slug(app_name, slug, LINUX_ASSOC_SLUG_CAP);

    if (icon_png && icon_png_len > 0) {
        cstr_fmt(dir_buf, LINUX_FS_PATH_CAP, "%s/icons/hicolor/256x256/apps", data_home);
        os_fs_mkdir_p(dir_buf);
        cstr_fmt(path_buf, LINUX_FS_PATH_CAP, "%s/%s.png", dir_buf, slug);
        if (os_fs_write_file_atomic(path_buf, icon_png, icon_png_len)) {
            chmod(path_buf, LINUX_ASSOC_FILE_MODE);
        }
    }

    cstr_fmt(dir_buf, LINUX_FS_PATH_CAP, "%s/applications", data_home);
    os_fs_mkdir_p(dir_buf);
    cstr_fmt(path_buf, LINUX_FS_PATH_CAP, "%s/%s.desktop", dir_buf, slug);

    linux_assoc_escape_exec(exe, exec_esc, LINUX_ASSOC_EXEC_CAP);
    isize body_len = cstr_fmt(
        body, LINUX_ASSOC_BODY_CAP,
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=%s\n"
        "Exec=\"%s\" %%F\n"
        "Icon=%s\n"
        "Terminal=false\n"
        "Categories=Utility;TextEditor;Development;\n"
        "MimeType=text/plain;text/markdown;text/csv;text/tab-separated-values;application/toml;"
        "text/x-csrc;text/x-chdr;text/x-c++src;text/x-python;application/json;text/html;text/css;"
        "application/javascript;text/x-shellscript;application/x-yaml;text/x-patch;\n"
        "StartupNotify=true\n",
        app_name, exec_esc, slug);

    b32 ok = (body_len > 0 && body_len < LINUX_ASSOC_BODY_CAP &&
              os_fs_write_file_atomic(path_buf, (const u8 *)body, body_len));
    if (ok) {
        chmod(path_buf, LINUX_ASSOC_FILE_MODE);
        linux_assoc_update_desktop_db(dir_buf);
    }

    scratch_end(scratch);
    return ok ? 1 : 0;
}

b32 os_unregister_open_with(const char *app_name, const char *const *exts, isize ext_count) {
    (void)exts;
    (void)ext_count;
#if defined(OS_HEADLESS_NO_DESKTOP) && OS_HEADLESS_NO_DESKTOP
    (void)app_name;
    return 1;
#endif
    if (!app_name || !app_name[0]) return 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *slug = arena_push(scratch.arena, char, LINUX_ASSOC_SLUG_CAP);
    char *data_home = arena_push(scratch.arena, char, LINUX_FS_PATH_CAP);
    char *apps_dir = arena_push(scratch.arena, char, LINUX_FS_PATH_CAP);
    char *path_buf = arena_push(scratch.arena, char, LINUX_FS_PATH_CAP);

    if (!linux_assoc_data_home(data_home, LINUX_FS_PATH_CAP)) {
        scratch_end(scratch);
        return 0;
    }
    linux_assoc_build_slug(app_name, slug, LINUX_ASSOC_SLUG_CAP);

    cstr_fmt(apps_dir, LINUX_FS_PATH_CAP, "%s/applications", data_home);
    cstr_fmt(path_buf, LINUX_FS_PATH_CAP, "%s/%s.desktop", apps_dir, slug);
    (void)os_fs_remove(path_buf);

    cstr_fmt(path_buf, LINUX_FS_PATH_CAP, "%s/icons/hicolor/256x256/apps/%s.png", data_home, slug);
    (void)os_fs_remove(path_buf);

    linux_assoc_update_desktop_db(apps_dir);
    scratch_end(scratch);
    return 1;
}

void os_sync_shell_icons(const char *app_name, b32 force_notify) {
    (void)app_name;
    (void)force_notify;
}
